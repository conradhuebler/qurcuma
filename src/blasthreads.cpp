// blasthreads.cpp - Run-time lookup of the BLAS thread knobs (see blasthreads.h for the reasoning).
// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
//
// Claude Generated 2026. In a .cpp rather than inline in the header because the Windows lookup needs
// <windows.h>, which must not leak into every file that sets a thread count.
#include "blasthreads.h"

#include <cstdlib>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#ifdef _OPENMP
#include <omp.h>
#endif

namespace {

/// Address of @p name in a BLAS library already loaded into the process, nullptr if there is none.
/// Windows has no global symbol namespace, so the DLL names the CI builds ship are asked one by one.
void* findSymbol(const char* name)
{
#ifdef _WIN32
    static const char* const modules[] = { "libopenblas.dll", "openblas.dll", "libopenblas64_.dll", "mkl_rt.2.dll" };
    for (const char* module : modules) {
        if (HMODULE handle = GetModuleHandleA(module)) {
            if (FARPROC symbol = GetProcAddress(handle, name))
                return reinterpret_cast<void*>(symbol);
        }
    }
    return nullptr;
#else
    return dlsym(RTLD_DEFAULT, name);
#endif
}

template <typename Fn>
Fn lookup(const char* name)
{
    return reinterpret_cast<Fn>(findSymbol(name));
}

/// The knobs, resolved once. The capitalised MKL entry points are the C API (argument by value); the
/// lowercase mkl_set_num_threads is the Fortran alias taking a pointer and must not be called by value.
struct BlasKnobs {
    using SetFn = void (*)(int);
    using GetFn = int (*)();
    SetFn mklSet = lookup<SetFn>("MKL_Set_Num_Threads");
    GetFn mklGet = lookup<GetFn>("MKL_Get_Max_Threads");
    void (*mklVersion)(char*, int) = lookup<void (*)(char*, int)>("MKL_Get_Version_String");
    SetFn openblasSet = lookup<SetFn>("openblas_set_num_threads");
    GetFn openblasGet = lookup<GetFn>("openblas_get_num_threads");
    GetFn openblasParallel = lookup<GetFn>("openblas_get_parallel");  // 0 sequential, 1 pthreads, 2 OpenMP
    char* (*openblasConfig)() = lookup<char* (*)()>("openblas_get_config");

    /// Only a pthread OpenBLAS needs openblas_set_num_threads (see blasthreads.h).
    bool openblasPthreads() const { return openblasSet && openblasParallel && openblasParallel() == 1; }
};

const BlasKnobs& knobs()
{
    static const BlasKnobs k;
    return k;
}

/// The process-wide part: MKL and a pthread OpenBLAS.
void setLibraryThreads(int threads)
{
    const BlasKnobs& k = knobs();
    if (k.mklSet)
        k.mklSet(threads);
    if (k.openblasPthreads())
        k.openblasSet(threads);
}

} // namespace

namespace qurcuma {

void limitBlasThreads()
{
    setLibraryThreads(1);
}

void setComputeThreads(int threads)
{
    if (threads < 1)
        threads = 1;
    if (std::getenv("QURCUMA_NO_COMPUTE_THREADS"))  // A/B switch for timings: leave every library at its default
        return;
#ifdef _OPENMP
    omp_set_num_threads(threads);
#endif
    setLibraryThreads(threads);
}

std::string blasDescription()
{
    const BlasKnobs& k = knobs();
    if (k.mklGet) {
        char version[256] = { 0 };
        if (k.mklVersion)
            k.mklVersion(version, int(sizeof(version)) - 1);
        return std::string(version[0] ? version : "oneMKL") + " (" + std::to_string(k.mklGet()) + " threads)";
    }
    if (k.openblasConfig) {
        const int mode = k.openblasParallel ? k.openblasParallel() : -1;
        const char* threading = mode == 0 ? "sequential" : mode == 1 ? "pthreads" : mode == 2 ? "OpenMP" : "threading unknown";
        std::string text = std::string(k.openblasConfig()) + " (" + threading;
        if (k.openblasGet)
            text += ", " + std::to_string(k.openblasGet()) + " threads";
        return text + ")";
    }
    return "neither oneMKL nor OpenBLAS found (reference BLAS, Accelerate or none)";
}

} // namespace qurcuma
