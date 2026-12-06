#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dpapi.h>

#include "Platform.h"

#pragma comment(lib, "crypt32.lib")

namespace Platform
{
    juce::String protectString (const juce::String& plainText)
    {
        if (plainText.isEmpty())
            return {};

        const auto utf8 = plainText.toStdString();
        DATA_BLOB in { (DWORD) utf8.size(), (BYTE*) utf8.data() };
        DATA_BLOB out {};

        if (! CryptProtectData (&in, L"VocalChain", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out))
            return {};

        juce::MemoryBlock block (out.pbData, out.cbData);
        LocalFree (out.pbData);
        return block.toBase64Encoding();
    }

    juce::String unprotectString (const juce::String& base64)
    {
        juce::MemoryBlock block;

        if (base64.isEmpty() || ! block.fromBase64Encoding (base64) || block.isEmpty())
            return {};

        DATA_BLOB in { (DWORD) block.getSize(), (BYTE*) block.getData() };
        DATA_BLOB out {};

        if (! CryptUnprotectData (&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out))
            return {};

        auto result = juce::String::fromUTF8 ((const char*) out.pbData, (int) out.cbData);
        SecureZeroMemory (out.pbData, out.cbData);
        LocalFree (out.pbData);
        return result;
    }

    int getProcessId()
    {
        return (int) GetCurrentProcessId();
    }
}
