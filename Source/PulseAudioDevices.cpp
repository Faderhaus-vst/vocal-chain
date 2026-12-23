#include "PulseAudioDevices.h"

#if JUCE_LINUX

#include <pthread.h>
#include <pulse/pulseaudio.h>
#include <sched.h>

using namespace juce;

namespace pulse
{
    namespace
    {
        struct DeviceInfo
        {
            String id, name;            // technischer Name, angezeigter Name (eindeutig)
            pa_sample_spec spec {};
            pa_channel_map map {};
        };

        struct Snapshot
        {
            std::vector<DeviceInfo> outputs, inputs;
            String defaultOutputId, defaultInputId;

            const DeviceInfo* find (const String& name, bool output) const
            {
                for (auto& d : output ? outputs : inputs)
                    if (d.name == name)
                        return &d;
                return nullptr;
            }
        };

        String applicationName()
        {
            if (auto* app = JUCEApplicationBase::getInstance())
                return app->getApplicationName();
            return "Faderhaus";
        }

        struct Lock
        {
            explicit Lock (pa_threaded_mainloop* m) : loop (m)   { pa_threaded_mainloop_lock (loop); }
            ~Lock()                                              { pa_threaded_mainloop_unlock (loop); }
            pa_threaded_mainloop* loop;
        };

        /** Eine Verbindung zum Sounddienst mit eigenem Thread. */
        struct Connection
        {
            ~Connection() { close(); }

            bool open (const String& name)
            {
                close();
                loop = pa_threaded_mainloop_new();
                if (loop == nullptr)
                    return false;

                context = pa_context_new (pa_threaded_mainloop_get_api (loop), name.toRawUTF8());
                pa_context_set_state_callback (context, [] (pa_context*, void* self)
                {
                    pa_threaded_mainloop_signal (static_cast<Connection*> (self)->loop, 0);
                }, this);

                // NOAUTOSPAWN: ohne laufenden Dienst lieber "kein Gerät" als ein ungefragt gestarteter
                if (pa_context_connect (context, nullptr, PA_CONTEXT_NOAUTOSPAWN, nullptr) < 0 || pa_threaded_mainloop_start (loop) < 0)
                {
                    close();
                    return false;
                }

                bool ready = false;
                {
                    const Lock l (loop);
                    for (;;)
                    {
                        const auto state = pa_context_get_state (context);
                        if (state == PA_CONTEXT_READY) { ready = true; break; }
                        if (! PA_CONTEXT_IS_GOOD (state)) break;
                        pa_threaded_mainloop_wait (loop);
                    }
                }

                if (! ready)
                    close();
                return ready;
            }

            void close()
            {
                if (loop != nullptr)
                    pa_threaded_mainloop_stop (loop);

                if (context != nullptr)
                {
                    pa_context_set_state_callback (context, nullptr, nullptr);
                    pa_context_set_subscribe_callback (context, nullptr, nullptr);
                    pa_context_disconnect (context);
                    pa_context_unref (context);
                    context = nullptr;
                }

                if (loop != nullptr)
                {
                    pa_threaded_mainloop_free (loop);
                    loop = nullptr;
                }
            }

            bool isReady() const
            {
                if (context == nullptr)
                    return false;
                const Lock l (loop);
                return pa_context_get_state (context) == PA_CONTEXT_READY;
            }

            /** Wartet auf das Ende einer Abfrage. Die Sperre muss gehalten sein. */
            void wait (pa_operation* op)
            {
                if (op == nullptr)
                    return;
                while (pa_operation_get_state (op) == PA_OPERATION_RUNNING && PA_CONTEXT_IS_GOOD (pa_context_get_state (context)))
                    pa_threaded_mainloop_wait (loop);
                pa_operation_unref (op);
            }

            pa_threaded_mainloop* loop = nullptr;
            pa_context* context = nullptr;
        };

        //==============================================================================
        /** Geräteliste und Kabel; meldet Änderungen (Gerät ein-/ausgesteckt, Standard gewechselt). */
        class Server
        {
        public:
            /** Bewusst nie zerstört: Aufrufe beim Beenden (statische Objekte) finden immer einen gültigen Dienst. */
            static Server& get()
            {
                static auto* server = new Server();
                return *server;
            }

            Snapshot snapshot()
            {
                const ScopedLock sl (mutex);
                if (! connect())
                    return {};

                if (dirty.exchange (false))
                    current = query();
                return current;
            }

            bool setDefaultSink (const String& id)
            {
                const ScopedLock sl (mutex);
                if (! connect())
                    return false;

                Success result { connection.loop };
                {
                    const Lock l (connection.loop);
                    connection.wait (pa_context_set_default_sink (connection.context, id.toRawUTF8(), Success::callback, &result));
                }
                dirty = true;
                return result.ok;
            }

            /** Modul laden; Nummer oder PA_INVALID_INDEX. */
            uint32_t load (const char* module, const String& arguments)
            {
                const ScopedLock sl (mutex);
                if (! connect())
                    return PA_INVALID_INDEX;

                struct Result { pa_threaded_mainloop* loop; uint32_t index = PA_INVALID_INDEX; } result { connection.loop };
                {
                    const Lock l (connection.loop);
                    connection.wait (pa_context_load_module (connection.context, module, arguments.toRawUTF8(),
                                                             [] (pa_context*, uint32_t index, void* r)
                                                             {
                                                                 static_cast<Result*> (r)->index = index;
                                                                 pa_threaded_mainloop_signal (static_cast<Result*> (r)->loop, 0);
                                                             }, &result));
                }
                dirty = true;
                if (result.index != PA_INVALID_INDEX)
                    ownModules.push_back (result.index);
                return result.index;
            }

            void unloadOwnModules()
            {
                const ScopedLock sl (mutex);
                if (ownModules.empty() || ! connection.isReady())
                    return;

                // rückwärts: das Mikrofon hängt am Ausgang
                for (auto i = ownModules.rbegin(); i != ownModules.rend(); ++i)
                {
                    Success result { connection.loop };
                    const Lock l (connection.loop);
                    connection.wait (pa_context_unload_module (connection.context, *i, Success::callback, &result));
                }
                ownModules.clear();
                dirty = true;
            }

            /** Technische Namen aller Quellen (auch Mikrofone aus eigenen Kabeln). */
            bool hasSource (const String& id)
            {
                for (auto& d : snapshot().inputs)
                    if (d.id == id)
                        return true;
                return false;
            }

            ChangeBroadcaster changes;

        private:
            struct Success
            {
                pa_threaded_mainloop* loop;
                bool ok = false;

                static void callback (pa_context*, int success, void* self)
                {
                    static_cast<Success*> (self)->ok = success != 0;
                    pa_threaded_mainloop_signal (static_cast<Success*> (self)->loop, 0);
                }
            };

            bool connect()
            {
                if (connection.isReady())
                    return true;

                // nicht bei jedem Aufruf neu versuchen (die Oberfläche fragt oft)
                const auto now = Time::getMillisecondCounter();
                if (lastAttempt != 0 && now - lastAttempt < 1500)
                    return false;
                lastAttempt = now;

                if (! connection.open (applicationName()))
                    return false;

                dirty = true;
                const Lock l (connection.loop);
                pa_context_set_subscribe_callback (connection.context, [] (pa_context*, pa_subscription_event_type_t, uint32_t, void* self)
                {
                    static_cast<Server*> (self)->dirty = true;
                    static_cast<Server*> (self)->changes.sendChangeMessage();
                }, this);

                if (auto* op = pa_context_subscribe (connection.context, (pa_subscription_mask_t) (PA_SUBSCRIPTION_MASK_SINK | PA_SUBSCRIPTION_MASK_SOURCE | PA_SUBSCRIPTION_MASK_SERVER),
                                                     nullptr, nullptr))
                    pa_operation_unref (op);
                return true;
            }

            Snapshot query()
            {
                struct Collect { pa_threaded_mainloop* loop; Snapshot s; StringArray monitorOf; } c { connection.loop, {}, {} };

                {
                    const Lock l (connection.loop);

                    connection.wait (pa_context_get_server_info (connection.context, [] (pa_context*, const pa_server_info* i, void* p)
                    {
                        auto& data = *static_cast<Collect*> (p);
                        if (i != nullptr)
                        {
                            data.s.defaultOutputId = String::fromUTF8 (i->default_sink_name);
                            data.s.defaultInputId = String::fromUTF8 (i->default_source_name);
                        }
                        pa_threaded_mainloop_signal (data.loop, 0);
                    }, &c));

                    connection.wait (pa_context_get_sink_info_list (connection.context, [] (pa_context*, const pa_sink_info* i, int end, void* p)
                    {
                        auto& data = *static_cast<Collect*> (p);
                        if (end == 0 && i != nullptr)
                            data.s.outputs.push_back ({ String::fromUTF8 (i->name), String::fromUTF8 (i->description), i->sample_spec, i->channel_map });
                        else
                            pa_threaded_mainloop_signal (data.loop, 0);
                    }, &c));

                    connection.wait (pa_context_get_source_info_list (connection.context, [] (pa_context*, const pa_source_info* i, int end, void* p)
                    {
                        auto& data = *static_cast<Collect*> (p);
                        if (end == 0 && i != nullptr)
                        {
                            data.s.inputs.push_back ({ String::fromUTF8 (i->name), String::fromUTF8 (i->description), i->sample_spec, i->channel_map });
                            data.monitorOf.add (i->monitor_of_sink_name != nullptr ? String::fromUTF8 (i->monitor_of_sink_name) : String());
                        }
                        else
                            pa_threaded_mainloop_signal (data.loop, 0);
                    }, &c));
                }

                // Namen eindeutig machen (zwei gleiche USB-Geräte), Mithör-Quellen nach ihrem Ausgang benennen
                const auto makeUnique = [] (std::vector<DeviceInfo>& list)
                {
                    std::map<String, int> seen;
                    for (auto& d : list)
                    {
                        if (d.name.isEmpty())
                            d.name = d.id;
                        if (const int n = ++seen[d.name]; n > 1)
                            d.name << " (" << n << ")";
                    }
                };

                makeUnique (c.s.outputs);
                for (size_t i = 0; i < c.s.inputs.size(); ++i)
                    for (auto& out : c.s.outputs)
                        if (out.id == c.monitorOf[(int) i])
                            c.s.inputs[i].name = monitorNameOf (out.name);
                makeUnique (c.s.inputs);

                // echte Eingänge zuerst, dann die Mithör-Quellen
                std::stable_partition (c.s.inputs.begin(), c.s.inputs.end(), [] (const DeviceInfo& d) { return ! d.id.endsWith (".monitor"); });
                return c.s;
            }

            CriticalSection mutex;
            Connection connection;
            Snapshot current;
            std::atomic<bool> dirty { true };
            uint32 lastAttempt = 0;
            std::vector<uint32_t> ownModules;
        };

        //==============================================================================
        class Device final : public AudioIODevice
        {
        public:
            Device (const String& outputName, const String& inputName)
                : AudioIODevice (outputName.isNotEmpty() ? outputName : inputName, pulse::typeName), outName (outputName), inName (inputName)
            {
                const auto s = Server::get().snapshot();
                if (const auto* d = s.find (outName, true))   { outInfo = *d; hasOut = true; }
                if (const auto* d = s.find (inName, false))   { inInfo = *d;  hasIn = true; }
            }

            ~Device() override { close(); }

            StringArray getOutputChannelNames() override   { return channelNames (outInfo, hasOut); }
            StringArray getInputChannelNames() override    { return channelNames (inInfo, hasIn); }

            Array<double> getAvailableSampleRates() override
            {
                // Der Sounddienst rechnet jede Rate um; die eigene des Geräts steht zuerst (sie wird Standard)
                Array<double> rates { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 };
                rates.addIfNotAlreadyThere (nativeRate());
                rates.sort();
                return rates;
            }

            Array<int> getAvailableBufferSizes() override   { return { 64, 128, 192, 256, 384, 480, 512, 768, 960, 1024, 2048 }; }
            int getDefaultBufferSize() override             { return 480; }

            String open (const BigInteger& inputs, const BigInteger& outputs, double rate, int buffer) override
            {
                close();
                lastError.clear();

                activeIn = hasIn ? inputs : BigInteger();
                activeOut = hasOut ? outputs : BigInteger();
                activeIn.setRange (getInputChannelNames().size(), activeIn.getHighestBit() + 2, false);
                activeOut.setRange (getOutputChannelNames().size(), activeOut.getHighestBit() + 2, false);

                if (activeIn.isZero() && activeOut.isZero())
                    return lastError = "The device is no longer available";

                sampleRate = rate > 0.0 ? rate : nativeRate();
                block = jlimit (32, 8192, buffer > 0 ? buffer : getDefaultBufferSize());

                if (! connection.open (applicationName()))
                    return lastError = "No connection to the sound server (PulseAudio/PipeWire)";

                String error;
                if (! activeIn.isZero())
                    error = connectStream (inStream, inInfo, true);
                if (error.isEmpty() && ! activeOut.isZero())
                    error = connectStream (outStream, outInfo, false);

                if (error.isNotEmpty())
                {
                    close();
                    return lastError = error;
                }

                opened = true;
                return {};
            }

            void close() override
            {
                stop();
                opened = false;

                if (connection.loop != nullptr)
                {
                    const Lock l (connection.loop);
                    for (auto** s : { &inStream, &outStream })
                        if (*s != nullptr)
                        {
                            pa_stream_set_state_callback (*s, nullptr, nullptr);
                            pa_stream_set_read_callback (*s, nullptr, nullptr);
                            pa_stream_set_write_callback (*s, nullptr, nullptr);
                            pa_stream_set_underflow_callback (*s, nullptr, nullptr);
                            pa_stream_disconnect (*s);
                            pa_stream_unref (*s);
                            *s = nullptr;
                        }
                }
                connection.close();
            }

            bool isOpen() override      { return opened; }
            bool isPlaying() override   { return callback != nullptr && ! broken.load(); }

            void start (AudioIODeviceCallback* c) override
            {
                if (! opened || c == nullptr || c == callback)
                    return;
                stop();

                const int ins = activeIn.countNumberOfSetBits(), outs = activeOut.countNumberOfSetBits();
                inBuffer.setSize (jmax (1, ins), block);
                outBuffer.setSize (jmax (1, outs), block);
                pendingFrames = 0;
                xruns = 0;
                broken = false;
                c->audioDeviceAboutToStart (this);

                const Lock l (connection.loop);
                callback = c;
                if (outStream != nullptr && inStream == nullptr)
                    pa_mainloop_api_once (pa_threaded_mainloop_get_api (connection.loop),
                                          [] (pa_mainloop_api*, void* self) { static_cast<Device*> (self)->writable(); }, this);
                if (inStream != nullptr)
                    pa_stream_flush (inStream, nullptr, nullptr);
                for (auto* s : { inStream, outStream })
                    if (s != nullptr)
                        if (auto* op = pa_stream_cork (s, 0, nullptr, nullptr))
                            pa_operation_unref (op);
            }

            void stop() override
            {
                AudioIODeviceCallback* old = nullptr;
                if (connection.loop != nullptr)
                {
                    // mit der Sperre läuft gerade kein Rückruf mehr
                    const Lock l (connection.loop);
                    std::swap (old, callback);
                    for (auto* s : { inStream, outStream })
                        if (s != nullptr && PA_STREAM_IS_GOOD (pa_stream_get_state (s)))
                            if (auto* op = pa_stream_cork (s, 1, nullptr, nullptr))
                                pa_operation_unref (op);
                }
                if (old != nullptr)
                    old->audioDeviceStopped();
            }

            String getLastError() override                    { return lastError; }
            int getCurrentBufferSizeSamples() override        { return block; }
            double getCurrentSampleRate() override            { return sampleRate; }
            int getCurrentBitDepth() override                 { return 32; }
            BigInteger getActiveOutputChannels() const override   { return activeOut; }
            BigInteger getActiveInputChannels() const override    { return activeIn; }
            int getOutputLatencyInSamples() override          { return latencyOf (outStream, 2 * block); }
            int getInputLatencyInSamples() override           { return latencyOf (inStream, block); }
            int getXRunCount() const noexcept override        { return xruns.load(); }

            const String outName, inName;

        private:
            static StringArray channelNames (const DeviceInfo& d, bool exists)
            {
                StringArray names;
                if (exists)
                    for (int i = 0; i < d.map.channels; ++i)
                        names.add (String::fromUTF8 (pa_channel_position_to_pretty_string (d.map.map[i])));
                return names;
            }

            double nativeRate() const
            {
                const auto rate = hasOut ? outInfo.spec.rate : hasIn ? inInfo.spec.rate : 0u;
                return rate > 0 ? (double) rate : 48000.0;
            }

            String connectStream (pa_stream*& stream, const DeviceInfo& info, bool record)
            {
                const Lock l (connection.loop);
                pa_sample_spec spec { PA_SAMPLE_FLOAT32NE, (uint32_t) roundToInt (sampleRate), (uint8_t) info.map.channels };
                stream = pa_stream_new (connection.context, record ? "Input" : "Output", &spec, &info.map);
                if (stream == nullptr)
                    return String (pa_strerror (pa_context_errno (connection.context)));

                const auto bytes = (uint32_t) (block * (int) pa_frame_size (&spec));
                pa_buffer_attr attr;
                attr.maxlength = (uint32_t) -1;
                attr.tlength = 3 * bytes;   // bei 10-ms-Blöcken 30 ms: ohne Echtzeit-Rechte braucht der Thread etwas Luft
                attr.prebuf = bytes;
                attr.minreq = bytes;
                attr.fragsize = bytes;

                pa_stream_set_state_callback (stream, [] (pa_stream* s, void* self) { static_cast<Device*> (self)->stateChanged (s); }, this);

                // DONT_MOVE: verschwindet das Gerät, soll der Strom enden statt still auf ein anderes umzuziehen
                const auto flags = (pa_stream_flags_t) (PA_STREAM_START_CORKED | PA_STREAM_ADJUST_LATENCY | PA_STREAM_DONT_MOVE
                                                        | PA_STREAM_INTERPOLATE_TIMING | PA_STREAM_AUTO_TIMING_UPDATE);
                int result;
                if (record)
                {
                    pa_stream_set_read_callback (stream, [] (pa_stream*, size_t, void* self) { static_cast<Device*> (self)->readable(); }, this);
                    result = pa_stream_connect_record (stream, info.id.toRawUTF8(), &attr, flags);
                }
                else
                {
                    if (activeIn.isZero())
                        pa_stream_set_write_callback (stream, [] (pa_stream*, size_t, void* self) { static_cast<Device*> (self)->writable(); }, this);
                    pa_stream_set_underflow_callback (stream, [] (pa_stream*, void* self) { ++static_cast<Device*> (self)->xruns; }, this);
                    result = pa_stream_connect_playback (stream, info.id.toRawUTF8(), &attr, flags, nullptr, nullptr);
                }

                while (result == 0 && pa_stream_get_state (stream) == PA_STREAM_CREATING)
                    pa_threaded_mainloop_wait (connection.loop);

                if (result < 0 || pa_stream_get_state (stream) != PA_STREAM_READY)
                    return String (pa_strerror (pa_context_errno (connection.context)));
                return {};
            }

            void stateChanged (pa_stream* s)
            {
                if (! PA_STREAM_IS_GOOD (pa_stream_get_state (s)) && ! broken.exchange (true) && callback != nullptr)
                    callback->audioDeviceError ("The device was disconnected");
                pa_threaded_mainloop_signal (connection.loop, 0);
            }

            /** Audio-Thread soll vor der Oberfläche drankommen. Ohne die Rechte dafür bleibt alles, wie es ist. */
            void raisePriority()
            {
                if (priorityRaised)
                    return;
                priorityRaised = true;
                sched_param param {};
                param.sched_priority = 10;
                pthread_setschedparam (pthread_self(), SCHED_RR | SCHED_RESET_ON_FORK, &param);
            }

            void process (int frames)
            {
                const int ins = activeIn.countNumberOfSetBits(), outs = activeOut.countNumberOfSetBits();
                outBuffer.clear();
                callback->audioDeviceIOCallbackWithContext (inBuffer.getArrayOfReadPointers(), ins, outBuffer.getArrayOfWritePointers(), outs, frames, {});
            }

            void sendOutput (int frames)
            {
                const int channels = outInfo.map.channels;
                interleaved.resize ((size_t) (frames * channels));
                std::fill (interleaved.begin(), interleaved.end(), 0.0f);
                int source = 0;
                for (int c = 0; c < channels; ++c)
                    if (activeOut[c])
                    {
                        const auto* from = outBuffer.getReadPointer (source++);
                        for (int i = 0; i < frames; ++i)
                            interleaved[(size_t) (i * channels + c)] = from[i];
                    }
                pa_stream_write (outStream, interleaved.data(), interleaved.size() * sizeof (float), nullptr, 0, PA_SEEK_RELATIVE);
            }

            void writable()
            {
                if (callback == nullptr)
                    return;   // noch nicht gestartet; start() stößt den ersten Block selbst an
                raisePriority();
                const auto bytes = (size_t) (block * outInfo.map.channels) * sizeof (float);
                for (int guard = 0; guard < 16; ++guard)
                {
                    const auto space = pa_stream_writable_size (outStream);
                    if (space == (size_t) -1 || space < bytes)
                        return;

                    process (block);
                    sendOutput (block);
                }
            }

            void readable()
            {
                raisePriority();
                const int channels = inInfo.map.channels;

                while (pa_stream_readable_size (inStream) > 0 && pa_stream_readable_size (inStream) != (size_t) -1)
                {
                    const void* data = nullptr;
                    size_t bytes = 0;
                    if (pa_stream_peek (inStream, &data, &bytes) < 0 || bytes == 0)
                        return;

                    const int frames = (int) (bytes / sizeof (float)) / channels;
                    const auto* samples = static_cast<const float*> (data);   // nullptr = Lücke, zählt als Stille

                    if (callback != nullptr)
                        for (int i = 0; i < frames; ++i)
                        {
                            int target = 0;
                            for (int c = 0; c < channels; ++c)
                                if (activeIn[c])
                                    inBuffer.setSample (target++, pendingFrames, samples != nullptr ? samples[i * channels + c] : 0.0f);

                            if (++pendingFrames == block)
                            {
                                pendingFrames = 0;
                                process (block);
                                if (outStream != nullptr)
                                    sendAfterInput();
                            }
                        }
                    pa_stream_drop (inStream);
                }
            }

            /** Ein- und Ausgang laufen mit eigenem Takt: hat sich zu viel angesammelt, einen Block auslassen. */
            void sendAfterInput()
            {
                pa_usec_t latency = 0;
                int negative = 0;
                if (pa_stream_get_latency (outStream, &latency, &negative) == 0 && negative == 0
                    && (double) latency * 1.0e-6 * sampleRate > 6.0 * block + 0.06 * sampleRate)
                {
                    ++xruns;
                    return;
                }
                sendOutput (block);
            }

            int latencyOf (pa_stream* s, int fallback)
            {
                if (s == nullptr || connection.loop == nullptr)
                    return 0;

                // aus dem Audio-Rückruf heraus ist die Sperre schon unsere
                const bool inside = pa_threaded_mainloop_in_thread (connection.loop) != 0;
                if (! inside)
                    pa_threaded_mainloop_lock (connection.loop);
                pa_usec_t latency = 0;
                int negative = 0;
                const bool ok = pa_stream_get_latency (s, &latency, &negative) == 0 && negative == 0;
                if (! inside)
                    pa_threaded_mainloop_unlock (connection.loop);
                return ok ? jmax (block, roundToInt ((double) latency * 1.0e-6 * sampleRate)) : fallback;
            }

            DeviceInfo outInfo, inInfo;
            bool hasOut = false, hasIn = false, opened = false, priorityRaised = false;
            Connection connection;
            pa_stream* inStream = nullptr;
            pa_stream* outStream = nullptr;
            AudioIODeviceCallback* callback = nullptr;
            BigInteger activeIn, activeOut;
            double sampleRate = 48000.0;
            int block = 480, pendingFrames = 0;
            AudioBuffer<float> inBuffer, outBuffer;
            std::vector<float> interleaved;
            std::atomic<int> xruns { 0 };
            std::atomic<bool> broken { false };
            String lastError;

            JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Device)
        };

        //==============================================================================
        class DeviceType final : public AudioIODeviceType, private ChangeListener
        {
        public:
            explicit DeviceType (bool withMonitors) : AudioIODeviceType (pulse::typeName), monitors (withMonitors)   { Server::get().changes.addChangeListener (this); }
            ~DeviceType() override                        { Server::get().changes.removeChangeListener (this); }

            void scanForDevices() override
            {
                snapshot = visibleSnapshot();
                signature = makeSignature (snapshot);
            }

            StringArray getDeviceNames (bool wantInputs) const override
            {
                StringArray names;
                for (auto& d : wantInputs ? snapshot.inputs : snapshot.outputs)
                    names.add (d.name);
                return names;
            }

            int getDefaultDeviceIndex (bool forInput) const override
            {
                const auto& list = forInput ? snapshot.inputs : snapshot.outputs;
                const auto& id = forInput ? snapshot.defaultInputId : snapshot.defaultOutputId;
                for (size_t i = 0; i < list.size(); ++i)
                    if (list[i].id == id)
                        return (int) i;
                return 0;
            }

            int getIndexOfDevice (AudioIODevice* device, bool asInput) const override
            {
                if (auto* d = dynamic_cast<Device*> (device))
                    return getDeviceNames (asInput).indexOf (asInput ? d->inName : d->outName);
                return -1;
            }

            bool hasSeparateInputsAndOutputs() const override   { return true; }

            AudioIODevice* createDevice (const String& outputName, const String& inputName) override
            {
                const auto s = Server::get().snapshot();
                const bool out = s.find (outputName, true) != nullptr, in = s.find (inputName, false) != nullptr;
                return out || in ? new Device (out ? outputName : String(), in ? inputName : String()) : nullptr;
            }

        private:
            /** Ohne das Mikrofon, das Vocal Chain selbst anlegt (als Eingang gewählt wäre es eine Rückkopplung). */
            Snapshot visibleSnapshot() const
            {
                auto s = Server::get().snapshot();
                s.inputs.erase (std::remove_if (s.inputs.begin(), s.inputs.end(), [this] (const DeviceInfo& d)
                                                { return (d.id.startsWith ("faderhaus_") && d.id.endsWith ("_mic")) || (! monitors && d.id.endsWith (".monitor")); }), s.inputs.end());
                return s;
            }

            static String makeSignature (const Snapshot& s)
            {
                String t = s.defaultOutputId + "|" + s.defaultInputId;
                for (auto* list : { &s.outputs, &s.inputs })
                    for (auto& d : *list)
                        t << "\n" << d.id << "\t" << d.name << "\t" << (int) d.spec.rate;
                return t;
            }

            void changeListenerCallback (ChangeBroadcaster*) override
            {
                // Lautstärke und Zustand ändern sich ständig: nur melden, was die Liste betrifft
                const auto now = visibleSnapshot();
                if (makeSignature (now) != signature)
                {
                    snapshot = now;
                    signature = makeSignature (now);
                    callDeviceChangeListeners();
                }
            }

            const bool monitors;
            Snapshot snapshot;
            String signature;
        };

        String quoted (const String& name)   { return "device.description=\"" + name + "\""; }
    }

    //==============================================================================
    std::unique_ptr<AudioIODeviceType> createDeviceType (bool withMonitors)   { return std::make_unique<DeviceType> (withMonitors); }

    String monitorNameOf (const String& outputName)         { return outputName + " Monitor"; }

    String defaultOutputName()
    {
        const auto s = Server::get().snapshot();
        for (auto& d : s.outputs)
            if (d.id == s.defaultOutputId)
                return d.name;
        return {};
    }

    double deviceRate (const String& name, bool isOutput)
    {
        const auto s = Server::get().snapshot();
        const auto* d = s.find (name, isOutput);
        return d != nullptr ? (double) d->spec.rate : 0.0;
    }

    bool setDefaultOutput (const String& name)
    {
        const auto s = Server::get().snapshot();
        const auto* d = s.find (name, true);
        return d != nullptr && Server::get().setDefaultSink (d->id);
    }

    bool createCable (const String& id, const String& outputName, const String& microphoneName)
    {
        auto& server = Server::get();

        const auto exists = [&server, &id]
        {
            for (auto& d : server.snapshot().outputs)
                if (d.id == id)
                    return true;
            return false;
        };

        if (! exists())
            server.load ("module-null-sink", "sink_name=" + id + " rate=48000 channels=2 sink_properties='" + quoted (outputName) + "'");
        if (! exists())
            return false;

        if (microphoneName.isNotEmpty() && ! server.hasSource (id + "_mic"))
            server.load ("module-remap-source", "master=" + id + ".monitor source_name=" + id + "_mic source_properties='" + quoted (microphoneName) + "'");
        return microphoneName.isEmpty() || server.hasSource (id + "_mic");
    }

    void removeCables()   { Server::get().unloadOwnModules(); }
}

#endif
