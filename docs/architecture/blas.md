# BLAS/LAPACK in qurcuma builds

curcuma's dense linear algebra (native xTB eigensolver `dsyevd`, EEQ `dsytrf`, the BLAS-3 calls of the
SCF and of the native QM engine) runs through BLAS/LAPACK when the build provides one, otherwise through
Eigen's own, much slower code. Decision of the maintainer (Dec 10, 2026): oneMKL for Linux, OpenBLAS for
Windows and macOS.

## What each package links (CI, `.github/workflows/build.yml`)

| Package | Library | CMake | How it gets into the package |
|---|---|---|---|
| Linux AppImage | oneMKL 2026.2 from Intel's apt repository (`intel-oneapi-mkl-core-devel-2026.2`), threaded layer `mkl_gnu_thread` on libgomp | `-DUSE_MKL=ON`, `MKLROOT` | copied unchanged into `usr/lib` (see below), licence in `usr/share/licenses/oneMKL/` |
| Windows zip (MSVC) | OpenBLAS 0.3.34 release zip `OpenBLAS-0.3.34-x64.zip` (pthreads, DYNAMIC_ARCH), pinned by SHA-256 | `-DUSE_BLAS=ON -DBLA_VENDOR=OpenBLAS -DCMAKE_PREFIX_PATH=<zip>` | `CMakeLists.txt` installs `libopenblas.dll` next to `qurcuma.exe`, licence in `licenses/` |
| macOS zip (Apple Silicon) | Homebrew `openblas` (version of the day; 0.3.34 on Dec 10, 2026, an OpenMP build on libomp) | as Windows, prefix `$(brew --prefix openblas)` | `macdeployqt` copies it and its gfortran runtime into `Contents/Frameworks` |

Before Dec 10, 2026 no CI build set `USE_BLAS` or `USE_MKL`: Linux shipped Ubuntu's reference `libblas.so.3`
(no LAPACK in the AppImage), macOS linked Apple Accelerate through FindBLAS, Windows no BLAS at all, and the
`dsyevd` path of the native xTB SCF was compiled out everywhere.

Local builds link whatever `find_package(BLAS)` in curcuma finds: with oneAPI's environment set (`MKLROOT`)
that is MKL (`mkl_gnu_thread`), even with `USE_MKL=OFF`; `USE_BLAS=ON` or `USE_MKL=ON` is needed for the
LAPACK code paths.

## oneMKL in the AppImage

- The Intel Simplified Software License allows redistribution of the binaries **without modification** and
  asks for the copyright notice and terms in the distribution. linuxdeploy rewrites the RUNPATH of every library
  it deploys, so MKL is excluded from it (`--exclude-library 'libmkl_*'`) and copied with `cp`.
- No RUNPATH is needed: `qurcuma` (RUNPATH `$ORIGIN/../lib`) has `libmkl_intel_lp64`, `libmkl_gnu_thread` and
  `libmkl_core` as direct dependencies, and `libmkl_core` dlopens its CPU-specific kernels (`libmkl_def`,
  `mc3`, `avx2`, `avx512`, `avx10`, `vml_*`) by absolute path from its own directory (checked with `LD_DEBUG`
  on oneMKL 2026.0). ldd does not list those, so the workflow copies them by name; `libmkl_vml_*` is loaded
  even for plain DGEMM/DSYEVD.
- On AMD Zen 5 (Ryzen 9 9950X3D) oneMKL 2026 loads `libmkl_def` whatever `MKL_ENABLE_INSTRUCTIONS` says; the
  AVX2/AVX-512 kernels are used on Intel CPUs only.

## Thread control

`src/blasthreads.{h,cpp}`: `limitBlasThreads()` at start-up, `setComputeThreads(n)` on every calculation
thread. OpenMP (per thread), MKL (`MKL_Set_Num_Threads`, process-wide) and a **pthread** OpenBLAS
(`openblas_set_num_threads`, process-wide pool) are set; an OpenMP-built OpenBLAS is left to OpenMP, because its
`openblas_set_num_threads` would also change the calling thread's OpenMP default. Symbols are looked up at run
time (dlsym; GetProcAddress on the OpenBLAS DLL on Windows). curcuma's `src/core/blas_threads.h` does the same.
Two calculations running at once share the process-wide counts.

## Smoke test

Every package is unpacked and `test_curcumajob` (GFN2, GFN1 and RHF water, about 0.3 s) runs against the
libraries inside it: Linux with `/opt/intel` moved away and three MKL code paths (`MKL_ENABLE_INSTRUCTIONS`
default, AVX2, SSE4_2), Windows with only the system directories on `PATH`, macOS with the test binary pointed
at the bundle's `Frameworks`. Its first line names the BLAS the process resolved (`qurcuma::blasDescription()`),
the line after the jobs shows that "1 thread" reached the library.

## Measured (CI runs of branch `ci/blas-mkl-openblas`, Dec 10-11, 2026)

| Package | before | with BLAS | test_curcumajob in the package reports |
|---|---|---|---|
| Linux AppImage | 283.2 MB | 435.6 MB (MKL files 506 MB unpacked) | oneMKL 2026.2, 2 threads, 1 after the jobs; AMD EPYC runner: `libmkl_def` |
| Windows zip | 53.9 MB | 66.7 MB | OpenBLAS 0.3.34 Zen, pthreads, 4 threads, 1 after the jobs |
| macOS zip | 49.8 MB | 57.6 MB | OpenBLAS 0.3.34 neoversen1, OpenMP (Apple M2 Pro runner) |

Added CI time: Linux 44 s (oneMKL install) + 16 s (smoke test), Windows 8 s, macOS 13 s. For the OpenMP build the
count printed after the jobs is the main thread's OpenMP default; the job thread's own setting is not visible there.

Speed (curcuma AppImage, same core as qurcuma; GFN2 on a 231-atom complex, Ryzen 9 9950X3D, where MKL runs its
generic kernels; two runs each, same energy): without BLAS / with oneMKL, single point 1.07 / 0.73 s (1 thread) and
0.80 / 0.41 s (16 threads), 20 fs MD 20.0 / 16.0 s and 11.2 / 7.1 s. Not measured on an Intel CPU or for qurcuma's
own GUI path.
