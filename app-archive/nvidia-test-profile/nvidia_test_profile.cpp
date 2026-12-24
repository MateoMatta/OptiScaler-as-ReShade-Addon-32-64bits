// NVIDIA driver profile only for the test programs: DLSS-SR / DLSS-RR overrides OFF. The global profile is never written.
// Usage: nvidia_test_profile.exe show | backup <new file> | create | delete
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <initializer_list>
#include "nvapi.h"
static const wchar_t* kProfile = L"OptiScaler tests (DLSS overrides off)";
static const wchar_t* kApps[] = { L"ngx_dlss_demo.exe", L"optiscaler_rr_test.exe" };
static const struct { NvU32 id; NvU32 value; } kSettings[] = {
    { 0x10E41E01, 0 }, // Enable DLSS-SR override
    { 0x10E41E02, 0 }, // Enable DLSS-RR override
    { 0x10E41DF3, 0 }, // Override DLSS-SR presets
    { 0x10E41DF7, 0 }, // Override DLSS-RR preset
};
static int Fail(const char* what, NvAPI_Status s) { NvAPI_ShortString t {}; NvAPI_GetErrorMessage(s, t); printf("ERROR %s: %d %s\n", what, s, t); return 1; }
static void Name(NvAPI_UnicodeString& out, const wchar_t* in) { memset(out, 0, sizeof(out)); wcscpy_s((wchar_t*) out, NVAPI_UNICODE_STRING_MAX, in); }
static void Show(NvDRSSessionHandle s, NvDRSProfileHandle p, const char* tag)
{
    NVDRS_PROFILE info {}; info.version = NVDRS_PROFILE_VER; if (NvAPI_DRS_GetProfileInfo(s, p, &info) != NVAPI_OK) return;
    printf("[%s] %ls apps=%u settings=%u\n", tag, (wchar_t*) info.profileName, info.numOfApps, info.numOfSettings);
    for (NvU32 i = 0; i < info.numOfSettings; ++i)
    {
        NVDRS_SETTING st {}; st.version = NVDRS_SETTING_VER; NvU32 n = 1;
        if (NvAPI_DRS_EnumSettings(s, p, i, &n, &st) != NVAPI_OK || n == 0) break;
        printf("  0x%08X = 0x%08X %ls\n", st.settingId, st.settingType == NVDRS_DWORD_TYPE ? st.u32CurrentValue : 0, (wchar_t*) st.settingName);
    }
}
int main(int argc, char** argv)
{
    const char* cmd = argc > 1 ? argv[1] : "show"; NvAPI_Status r;
    if ((r = NvAPI_Initialize()) != NVAPI_OK) return Fail("init", r);
    NvDRSSessionHandle s; NvDRSProfileHandle p = nullptr;
    if ((r = NvAPI_DRS_CreateSession(&s)) != NVAPI_OK) return Fail("session", r);
    if ((r = NvAPI_DRS_LoadSettings(s)) != NVAPI_OK) return Fail("load", r);
    NvAPI_UnicodeString name; Name(name, kProfile);
    const bool exists = NvAPI_DRS_FindProfileByName(s, name, &p) == NVAPI_OK;
    if (!strcmp(cmd, "backup") && argc > 2)
    {
        wchar_t path[MAX_PATH] {}; MultiByteToWideChar(CP_ACP, 0, argv[2], -1, path, MAX_PATH);
        if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) return puts("ERROR backup file already exists"), 1;
        NvAPI_UnicodeString file; Name(file, path); if ((r = NvAPI_DRS_SaveSettingsToFile(s, file)) != NVAPI_OK) return Fail("backup", r);
        puts("BACKUP_OK");
    }
    else if (!strcmp(cmd, "create"))
    {
        if (exists) return puts("ERROR the test profile already exists"), 1;
        for (auto app : kApps)
        {
            NvAPI_UnicodeString a; Name(a, app); NVDRS_APPLICATION found {}; found.version = NVDRS_APPLICATION_VER; NvDRSProfileHandle other;
            if (NvAPI_DRS_FindApplicationByName(s, a, &other, &found) == NVAPI_OK) return printf("ERROR %ls already belongs to a profile\n", app), 1;
        }
        NVDRS_PROFILE info {}; info.version = NVDRS_PROFILE_VER; Name(info.profileName, kProfile);
        if ((r = NvAPI_DRS_CreateProfile(s, &info, &p)) != NVAPI_OK) return Fail("create profile", r);
        for (auto app : kApps)
        {
            NVDRS_APPLICATION a {}; a.version = NVDRS_APPLICATION_VER; Name(a.appName, app); Name(a.userFriendlyName, app);
            if ((r = NvAPI_DRS_CreateApplication(s, p, &a)) != NVAPI_OK) return Fail("add application", r);
        }
        for (auto& k : kSettings)
        {
            NVDRS_SETTING st {}; st.version = NVDRS_SETTING_VER; st.settingId = k.id; st.settingType = NVDRS_DWORD_TYPE; st.u32CurrentValue = k.value;
            if ((r = NvAPI_DRS_SetSetting(s, p, &st)) != NVAPI_OK) return Fail("set setting", r);
        }
        if ((r = NvAPI_DRS_SaveSettings(s)) != NVAPI_OK) return Fail("save", r); // nothing is stored before this line
        puts("CREATE_OK"); Show(s, p, "test");
    }
    else if (!strcmp(cmd, "delete"))
    {
        if (!exists) return puts("ERROR no test profile"), 1;
        if ((r = NvAPI_DRS_DeleteProfile(s, p)) != NVAPI_OK) return Fail("delete", r);
        if ((r = NvAPI_DRS_SaveSettings(s)) != NVAPI_OK) return Fail("save", r);
        puts("DELETE_OK");
    }
    else if (!strcmp(cmd, "show"))
    {
        NvDRSProfileHandle base; if (NvAPI_DRS_GetBaseProfile(s, &base) == NVAPI_OK) Show(s, base, "global");
        if (exists) Show(s, p, "test"); else puts("[test] not present");
    }
    else return puts("usage: show | backup <new file> | create | delete"), 2;
    NvAPI_DRS_DestroySession(s); NvAPI_Unload(); return 0;
}
