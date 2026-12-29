//
//  scChildEnvironment.h
//  ofxOceanodeSuperCollider
//
//  The environment scsynth and sclang are started with: the app's own,
//  without what a debugger injects into it. Run from Xcode, the app carries
//  DYLD_INSERT_LIBRARIES, DYLD_LIBRARY_PATH, the Metal capture interposer and
//  more; a scsynth that inherits them loads them into its VST plugins, and
//  SWAM instruments then play silence for the whole process. Measured
//  2026-12-29: one score rendered with the Xcode-run app's environment, both
//  SWAMs silent all through; with this one, both heard.
//
#pragma once

#if !defined(_WIN32)
#include <cstring>
#include <string>
#include <vector>

extern char **environ;

class scChildEnvironment {
public:
    // replaceHome: start the child with this HOME instead of the app's.
    explicit scChildEnvironment(const std::string& replaceHome = std::string()) {
        for(char** e = environ; e != nullptr && *e != nullptr; e++) {
            if(injectedByDebugger(*e)) continue;
            if(!replaceHome.empty() && std::strncmp(*e, "HOME=", 5) == 0) continue;
            strings.push_back(*e);
        }
        if(!replaceHome.empty()) strings.push_back("HOME=" + replaceHome);
        for(auto& entry : strings) pointers.push_back(const_cast<char*>(entry.c_str()));
        pointers.push_back(nullptr);
    }
    char** data() { return pointers.data(); }

    static bool injectedByDebugger(const char* entry) {
        static const char* prefixes[] = {
            "DYLD_", "__XPC_DYLD_", "__XCODE_", "METAL_", "MTL", "GPUTOOLS_", "DYMTL_",
            "OS_ACTIVITY_", "OS_LOG_", "IDE_DISABLED_", "CA_ASSERT_", "CA_DEBUG_", "PERFC_",
            "LLVM_PROFILE_FILE=", "SQLITE_ENABLE_THREAD_ASSERTIONS=", "MallocNanoZone=",
            "NSUnbufferedIO=", "SWIFTUI_VIEW_DEBUG=", "GT_LAUNCH_UUID=", "CFLOG_FORCE_DISABLE_STDERR="
        };
        for(const char* prefix : prefixes)
            if(std::strncmp(entry, prefix, std::strlen(prefix)) == 0) return true;
        return false;
    }

private:
    std::vector<std::string> strings;
    std::vector<char*> pointers;
};
#endif
