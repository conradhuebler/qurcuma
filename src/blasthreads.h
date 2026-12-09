// blasthreads.h - The thread count of a calculation also for the OpenMP libraries underneath it.
// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
//
// Claude Generated 2026 - qurcuma links the threaded MKL layer (mkl_gnu_thread). Left alone, every
// dense BLAS/LAPACK call starts as many MKL threads as there are cores, on top of the thread count
// of the calculation: a small B3LYP run with "1 thread" was about 15 times slower than with 2
// (water 1.37 s against 0.094 s, CPU time 8.7 times the wall time). curcuma's program sets
// MKL_Set_Num_Threads(1) at start-up and lets a heavy solve raise it locally (BlasThreadScope);
// the library does the local part, so the start-up call is the one missing here.
//
// What measured (water B3LYP/def2-SVP, "1 thread", Dec 9, 2026): the MKL call alone changed
// nothing. The dense maths here goes through the system OpenBLAS/LAPACK, an OpenMP build, whose team
// size is the OpenMP default (32 threads on this machine) unless omp_set_num_threads is called on the
// thread that computes; that is a per-thread setting and a QThread does not inherit it. With the
// default team a "1 thread" run took 1.5 s per step (CPU time 8.7 times the wall time), with
// OMP_NUM_THREADS=1 0.18 s. setComputeThreads therefore is called at the start of every in-process
// calculation on its own thread.
//
// Looked up with dlsym, not declared: the symbol is absent in builds without MKL and on Windows, and
// a weak extern fails to link on macOS (the reason curcuma's blas_threads.h does the same).
// The capitalised C entry point takes its argument by value; the lowercase one is the Fortran alias.
#pragma once

#include <cstdlib>

#ifndef _WIN32
#include <dlfcn.h>
#endif
#ifdef _OPENMP
#include <omp.h>
#endif

namespace qurcuma {

/// Set MKL to one thread if it is loaded; a no-op otherwise. Call once at start-up.
inline void limitBlasThreads()
{
#ifndef _WIN32
    using SetThreadsFn = void (*)(int);
    if (auto set = reinterpret_cast<SetThreadsFn>(dlsym(RTLD_DEFAULT, "MKL_Set_Num_Threads")))
        set(1);
#endif
}

/// Make the OpenMP team of the CALLING thread (and MKL, if loaded) @p threads wide. Call it on the
/// thread that runs the calculation, before curcuma is entered; values below 1 count as 1.
inline void setComputeThreads(int threads)
{
    if (threads < 1)
        threads = 1;
    if (std::getenv("QURCUMA_NO_COMPUTE_THREADS"))  // A/B switch for timings: leave OpenMP at its default
        return;
#ifdef _OPENMP
    omp_set_num_threads(threads);
#endif
#ifndef _WIN32
    using SetThreadsFn = void (*)(int);
    if (auto set = reinterpret_cast<SetThreadsFn>(dlsym(RTLD_DEFAULT, "MKL_Set_Num_Threads")))
        set(threads);
#endif
}

} // namespace qurcuma
