// wavefunction.h - Wavefunction of a curcuma state file (GFN1/GFN2 or native ab-initio QM)
// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
//
// Claude Generated 2026. Reads the curcuma "curcuma-wavefunction" state file, version 1
// (curcuma docs/WAVEFUNCTION_IO.md), JSON or CBOR. qurcuma parses the file itself and needs no
// curcuma API, so it works with every curcuma it is built against. Two layouts, told apart by the
// file's "method":
//
// GFN1/GFN2 ("gfn1" | "gfn2", writer xtb_wavefunction_io.cpp), valence electrons only:
//  - basis.shells: per shell its atom, angular momentum l (s, p, d) and the contracted Gaussians
//    fitted to a Slater function (STO-NG). The contraction coefficients already contain the
//    primitive normalisation N = (2a/pi)^(3/4) (4a)^(l/2) / sqrt((2l-1)!!) of x^l exp(-a r^2)
//    (curcuma STO_CGTO.hpp), orthogonalised shells carry their partner's primitives appended.
//  - spherical AOs in the order s; p: y,z,x; d: m = -2,-1,0,+1,+2 (curcuma xtb_ao_utils.hpp);
//    restricted orbitals only; Mulliken charges in scc.
//
// Native ab-initio QM ("qm", writer qm_wavefunction_io.cpp; hf, hf-3c, lda, pbe, b3lyp, tpss,
// scan, -d4), all electrons except ECP cores:
//  - basis_set.cartesian_functions: one entry per cartesian function as the engine holds it
//    (atom, type code 0 s, 1-3 px py pz, 4-9 xx yy zz xy xz yz, 10-19 f and 20-34 g in
//    lexicographic order xxx, xxy, xxz, ...), phi = sum_k c_k x^a y^b z^c exp(-a_k r^2) in Bohr.
//    The coefficients contain the primitive normalisation and the renormalisation of the whole
//    contraction to <phi|phi> = 1 per cartesian function (curcuma basissetparser.hpp makeOrbital,
//    qm_integrals.cpp primitiveNorm / normalizeOrbitalSelfOverlap).
//  - basis_set.cartesian_to_spherical: Q as (row, col, value) triplets, rows = cartesian functions,
//    cols = the nbf functions the orbitals refer to (absent: the orbitals are over the cartesian
//    functions themselves, -qm.cartesian_d true or a basis without d).
//  - orbitals: restricted (occupations 2/0), or "alpha" and "beta" blocks (occupations 1/0).
//
// In memory both layouts end up in the same general form, which the grid code evaluates:
// cartesian functions plus a sparse transform T from them to the file's AOs, so that
//   AO_j(r) = sum_i T_ij phi_i(r),   psi_k(r) = sum_j C_jk AO_j(r).
// The evaluation on a grid is in orbitalgrid.h; this file is data and parsing only.
#pragma once

#include <QString>
#include <QStringList>

#include <array>
#include <vector>

namespace wfn {

/// One contracted shell of a GFN basis (Claude Generated 2026). Kept for the GFN layout only.
struct Shell {
    int atom = 0;                       ///< index of the atom carrying the shell
    int l = 0;                          ///< angular momentum: 0 s, 1 p, 2 d
    std::vector<double> exponents;      ///< Gaussian exponents a_k (1/Bohr^2)
    std::vector<double> coefficients;   ///< contraction coefficients incl. primitive normalisation
};

/// One contracted cartesian Gaussian x^lx y^ly z^lz sum_k c_k exp(-a_k r^2), r from its atom in
/// Bohr (Claude Generated 2026). Both file layouts are converted into a list of these.
struct CartesianFunction {
    int atom = 0;
    int lx = 0, ly = 0, lz = 0;
    std::vector<double> exponents;      ///< 1/Bohr^2
    std::vector<double> coefficients;   ///< include every normalisation factor
    int l() const { return lx + ly + lz; }
};

/// Non-zero element T(cartesian, ao) of the cartesian-to-AO transform.
struct TransformEntry {
    int cartesian = 0;
    int ao = 0;
    double value = 0.0;
};

/// Energies, occupations and coefficients of one spin channel (or of the restricted orbitals).
struct OrbitalSet {
    std::vector<double> energies;       ///< MO energies (Eh), ascending
    std::vector<double> occupations;    ///< 0..2 (restricted) or 0..1 (one spin)
    std::vector<std::vector<double>> coefficients;  ///< [mo][ao]
    int count() const { return int(coefficients.size()); }
};

/// Contents of one state file, or of an in-memory result of the same shape (Claude Generated 2026).
struct Wavefunction {
    QString source;                     ///< file path or a label for an in-memory result
    QString method;                     ///< "gfn1" | "gfn2" | "qm"
    QString functional;                 ///< qm: "hf", "b3lyp", ... (settings.functional); empty for GFN
    QString functionalLabel;            ///< qm: curcuma's long label (exchange and correlation parts)
    QString basisName;                  ///< qm: "def2-SVP", ...; GFN: empty
    QString ecp;                        ///< qm: settings.ecp ("auto", "none", ...)
    bool converged = false;
    int scfIterations = 0;

    std::vector<int> atomicNumbers;
    QStringList elements;               ///< symbols, same order as atomicNumbers
    std::vector<std::array<double, 3>> positionsAngstrom;
    double electrons = 0.0;             ///< electrons as the file states them (GFN: valence; qm: without ECP cores)
    int charge = 0;                     ///< qm files only (molecule.charge); GFN: 0
    int unpairedElectrons = 0;
    double totalEnergy = 0.0;           ///< Eh; valid only when hasEnergy (qm: SCF energy without D4/gCP)
    bool hasEnergy = false;

    std::vector<double> atomicCharges;  ///< Mulliken charges (e), one per atom; may be empty (qm: none)

    std::vector<Shell> shells;          ///< GFN layout as read; empty for qm files
    std::vector<CartesianFunction> cartesian;  ///< general form, both layouts; empty without orbitals
    std::vector<TransformEntry> transform;     ///< cartesian -> AO, both layouts
    int nao = 0;                        ///< number of AOs the coefficients refer to

    bool restricted = true;
    OrbitalSet alpha;                   ///< restricted orbitals, or the alpha channel
    OrbitalSet beta;                    ///< beta channel; empty when restricted

    // Restricted views (the alpha channel), kept for the GFN code paths.
    const std::vector<double>& energies() const { return alpha.energies; }
    const std::vector<double>& occupations() const { return alpha.occupations; }

    bool isQm() const { return method == QLatin1String("qm"); }
    int atomCount() const { return int(atomicNumbers.size()); }
    bool hasOrbitals() const { return !cartesian.empty() && !alpha.coefficients.empty(); }
    /// Number of AOs the coefficients refer to (GFN: sum of 2l+1; qm: nbf).
    int aoCount() const { return nao; }
    /// Orbitals of one channel (beta = false: restricted or alpha).
    const OrbitalSet& channel(bool betaChannel) const { return betaChannel && !restricted ? beta : alpha; }
    /// Highest occupied MO of a channel: restricted occupation > 1, one spin > 0.5; -1 if none.
    int homoIndex(bool betaChannel = false) const;
    /// Sum of the occupations over both channels; equals the electron count for a consistent file.
    double occupationSum() const;
    /// Electrons of the nuclei that the file does not hold: sum Z - charge - electrons
    /// (GFN: the cores; qm with an ECP: the ECP cores; qm all-electron: 0).
    int missingCoreElectrons() const;
};

/// True for a .json/.cbor file that names itself "curcuma-wavefunction" (cheap byte scan).
bool isStateFile(const QString& path);

/// Read a state file (JSON, or CBOR by extension or content). false: reason in @p error.
bool readStateFile(const QString& path, Wavefunction& wf, QString& error);

/// Parse the document bytes of a state file; @p cbor selects the encoding. Used by readStateFile and
/// by callers that hold the document in memory (e.g. an in-process curcuma run).
bool parseStateDocument(const QByteArray& data, bool cbor, Wavefunction& wf, QString& error);

}  // namespace wfn
