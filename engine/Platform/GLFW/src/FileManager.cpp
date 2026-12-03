#include <ForgeSim/Platform/FileManager.hpp>

#include <stdexcept>
#include <system_error>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shlobj.h>
#endif

namespace ForgeSim::Platform
{
    void RevealInFileManager(const std::filesystem::path& path)
    {
        if (path.empty()) throw std::invalid_argument("No file or folder was selected.");
        const auto absolute = std::filesystem::absolute(path).lexically_normal();
        if (!std::filesystem::exists(absolute))
            throw std::runtime_error("The file or folder no longer exists. Refresh the Asset Browser.");
#if defined(_WIN32)
        const HRESULT initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        if (FAILED(initialized) && initialized != RPC_E_CHANGED_MODE)
            throw std::system_error(static_cast<int>(initialized), std::system_category(), "Initialize Explorer integration");
        struct Apartment
        {
            bool owned;
            ~Apartment() { if (owned) CoUninitialize(); }
        } apartment{SUCCEEDED(initialized)};

        PIDLIST_ABSOLUTE item = nullptr;
        const HRESULT parsed = SHParseDisplayName(absolute.c_str(), nullptr, &item, 0, nullptr);
        struct ItemList
        {
            PIDLIST_ABSOLUTE value;
            ~ItemList() { CoTaskMemFree(value); }
        } itemList{item};
        if (FAILED(parsed))
            throw std::system_error(static_cast<int>(parsed), std::system_category(), "Locate item in Explorer");
        // With zero children the absolute item ID identifies the item to select
        // in its parent folder. No command line or shell quoting is involved.
        const HRESULT opened = SHOpenFolderAndSelectItems(item, 0, nullptr, 0);
        if (FAILED(opened))
            throw std::system_error(static_cast<int>(opened), std::system_category(), "Show item in Explorer");
#else
        throw std::runtime_error("Show in Explorer is currently available on Windows only.");
#endif
    }
}
