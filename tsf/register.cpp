#include "globals.h"
#include <wrl/client.h>

namespace {
using Microsoft::WRL::ComPtr;
constexpr wchar_t key[] =
    L"Software\\Classes\\CLSID\\{D7B1C618-9F3E-4E7B-B96E-5C13D1A5B4C2}\\InprocServer32";
const GUID categories[] = {GUID_TFCAT_TIP_KEYBOARD, GUID_TFCAT_TIPCAP_IMMERSIVESUPPORT,
                           GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT};

HRESULT setString(const wchar_t* name, const wchar_t* value) {
    return HRESULT_FROM_WIN32(RegSetKeyValueW(HKEY_LOCAL_MACHINE, key, name, REG_SZ, value,
                              DWORD((wcslen(value) + 1) * sizeof(wchar_t))));
}

// Machine registration only. The unelevated service enables its own language
// profile for the requesting user, never the account supplying UAC credentials.
HRESULT updateRegistration(bool install) {
    wchar_t path[MAX_PATH]{};
    const auto length = GetModuleFileNameW(g_hInst, path, MAX_PATH);
    if (!length || length >= MAX_PATH) return HRESULT_FROM_WIN32(ERROR_BAD_PATHNAME);

    wchar_t existing[MAX_PATH]{};
    DWORD bytes = sizeof(existing);
    auto status = RegGetValueW(HKEY_LOCAL_MACHINE, key, nullptr, RRF_RT_REG_SZ,
                               nullptr, existing, &bytes);
    if (status != ERROR_SUCCESS && status != ERROR_FILE_NOT_FOUND)
        return HRESULT_FROM_WIN32(status);
    if (status == ERROR_SUCCESS && _wcsicmp(existing, path) != 0)
        return HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS);
    if (!install && status == ERROR_FILE_NOT_FOUND) return S_OK;

    ComPtr<ITfInputProcessorProfileMgr> profiles;
    HRESULT hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&profiles));
    if (FAILED(hr)) return hr;
    ComPtr<ITfCategoryMgr> manager;
    hr = CoCreateInstance(CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER,
                          IID_PPV_ARGS(&manager));
    if (FAILED(hr)) return hr;

    const auto& clsid = CLSID_WeaselFluentTextService;
    const auto& profile = GUID_WeaselFluentProfile;
    if (install) {
        hr = setString(nullptr, path);
        if (SUCCEEDED(hr)) hr = setString(L"ThreadingModel", L"Apartment");
        for (const auto& category : categories)
            if (SUCCEEDED(hr)) hr = manager->RegisterCategory(clsid, category, clsid);
        if (SUCCEEDED(hr))
            hr = profiles->RegisterProfile(clsid, TEXTSERVICE_LANGID, profile, TEXTSERVICE_DESC,
                ULONG(wcslen(TEXTSERVICE_DESC)), path, length, 0, nullptr, 0, FALSE, 0);
        if (SUCCEEDED(hr) || status == ERROR_SUCCESS) return hr;
        // Undo partial writes for a fresh registration, keeping the first error.
    } else {
        hr = profiles->UnregisterProfile(clsid, TEXTSERVICE_LANGID, profile, 0);
        if (FAILED(hr)) return hr;
    }
    for (const auto& category : categories) {
        HRESULT result = manager->UnregisterCategory(clsid, category, clsid);
        if (SUCCEEDED(hr) && FAILED(result)) hr = result;
    }
    const auto removed = RegDeleteKeyW(HKEY_LOCAL_MACHINE, key);
    return FAILED(hr) ? hr : HRESULT_FROM_WIN32(removed);
}

HRESULT run(bool install) {
    const auto apartment = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(apartment) && apartment != RPC_E_CHANGED_MODE) return apartment;
    const HRESULT result = updateRegistration(install);
    if (SUCCEEDED(apartment)) CoUninitialize();
    return result;
}
}

STDAPI DllRegisterServer() { return run(true); }
STDAPI DllUnregisterServer() { return run(false); }
