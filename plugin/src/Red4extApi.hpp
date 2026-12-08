// Minimal copy of the RED4ext plugin API (RED4ext.SDK, include/RED4ext/Api/v1, MIT License, (c) Octavian Dima /
// WopsS and contributors). Only the plain structs the loader passes to a plugin are needed here: this plugin does
// not touch the game's memory or its RTTI, so it doesn't need the rest of the SDK.
#pragma once
#include <cstdint>
#include <windows.h>

namespace Red4ext
{
using PluginHandle = HMODULE;

struct SemVer
{
    struct PrereleaseInfo
    {
        uint32_t type;
        uint32_t number;
    };
    uint8_t major;
    uint16_t minor;
    uint32_t patch;
    PrereleaseInfo prerelease;
};

struct FileVer
{
    uint16_t major;
    uint16_t minor;
    uint16_t build;
    uint16_t revision;
};

enum class EMainReason : uint8_t
{
    Load = 0,
    Unload
};

struct PluginInfo
{
    SemVer sdk;
    const wchar_t* name;
    const wchar_t* author;
    SemVer version;
    FileVer runtime;
};

struct Logger
{
    void (*Trace)(PluginHandle, const char*);
    void (*TraceF)(PluginHandle, const char*, ...);
    void (*TraceW)(PluginHandle, const wchar_t*);
    void (*TraceWF)(PluginHandle, const wchar_t*, ...);
    void (*Debug)(PluginHandle, const char*);
    void (*DebugF)(PluginHandle, const char*, ...);
    void (*DebugW)(PluginHandle, const wchar_t*);
    void (*DebugWF)(PluginHandle, const wchar_t*, ...);
    void (*Info)(PluginHandle, const char*);
    void (*InfoF)(PluginHandle, const char*, ...);
    void (*InfoW)(PluginHandle, const wchar_t*);
    void (*InfoWF)(PluginHandle, const wchar_t*, ...);
    void (*Warn)(PluginHandle, const char*);
    void (*WarnF)(PluginHandle, const char*, ...);
    void (*WarnW)(PluginHandle, const wchar_t*);
    void (*WarnWF)(PluginHandle, const wchar_t*, ...);
    void (*Error)(PluginHandle, const char*);
    void (*ErrorF)(PluginHandle, const char*, ...);
    void (*ErrorW)(PluginHandle, const wchar_t*);
    void (*ErrorWF)(PluginHandle, const wchar_t*, ...);
    void (*Critical)(PluginHandle, const char*);
    void (*CriticalF)(PluginHandle, const char*, ...);
    void (*CriticalW)(PluginHandle, const wchar_t*);
    void (*CriticalWF)(PluginHandle, const wchar_t*, ...);
};

struct Sdk
{
    SemVer* runtime;
    Logger* logger;
    void* hooking;
    void* gameStates;
    void* scripts;
};

// API version 1 reported as 0 (RED4EXT_API_VERSION_1_COMPAT_0): the structs are the same, and older loaders load it too
constexpr uint32_t ApiVersion = 0;
} // namespace Red4ext
