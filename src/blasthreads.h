// blasthreads.h - The thread count of a calculation also for the OpenMP and BLAS libraries underneath it.
// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
//
// Claude Generated 2026 - qurcuma links a threaded BLAS/LAPACK: oneMKL (mkl_gnu_thread) in the Linux CI
// build and in local MKL builds (CMake's FindBLAS picks MKL up from $MKLROOT), OpenBLAS in the Windows and
// macOS CI builds, otherwise whatever FindBLAS finds (on the development machine MKL first, then the
// distribution's single-threaded reference BLAS/LAPACK). Left alone, every dense BLAS/LAPACK call
// starts as many threads as there are cores, on top of the thread count of the calculation: a small
// B3LYP run with "1 thread" was about 15 times slower than with 2 (water 1.37 s against 0.094 s, CPU
// time 8.7 times the wall time).
//
// Each library has its own knob, and they differ in scope:
// - OpenMP (and every OpenMP-threaded BLAS: MKL gnu_thread, OpenBLAS built with USE_OPENMP): the team
//   size is a per-thread setting (omp_set_num_threads on the thread that computes); a QThread does not
//   inherit it. Measured Dec 9, 2026 (water B3LYP/def2-SVP, "1 thread"): 1.5 s per step with the
//   default team, 0.18 s with OMP_NUM_THREADS=1.
// - MKL: MKL_Set_Num_Threads is process-wide and wins over the OpenMP setting once called.
// - OpenBLAS built with pthreads (the Windows release zip, typically Homebrew): one process-wide pool
//   sized by openblas_set_num_threads; OpenMP settings do not reach it. In an OpenMP build the same
//   call also runs omp_set_num_threads on the calling thread, so it is only made for pthread builds
//   (openblas_get_parallel() == 1).
// The process-wide knobs mean two calculations running at the same time share one BLAS thread count:
// the last setComputeThreads wins.
//
// The libraries are looked up at run time (dlsym, GetProcAddress), not declared: a symbol is absent in
// builds without that library, and a weak extern fails to link on macOS (curcuma's
// src/core/blas_threads.h does the same lookups and must stay consistent with this file).
#pragma once

#include <string>

namespace qurcuma {

/// Set MKL and a pthread OpenBLAS to one thread if they are loaded; a no-op otherwise. Call once at
/// start-up.
void limitBlasThreads();

/// Make the OpenMP team of the CALLING thread, MKL and a pthread OpenBLAS @p threads wide. Call it on
/// the thread that runs the calculation, before curcuma is entered; values below 1 count as 1.
void setComputeThreads(int threads);

/// One line naming the BLAS library found in the process, its threading and thread count, e.g.
/// "OpenBLAS 0.3.34 DYNAMIC_ARCH ... (pthreads, 4 threads)" or "Intel(R) oneMKL ... (4 threads)".
/// For the CI smoke test and diagnostics.
std::string blasDescription();

} // namespace qurcuma
