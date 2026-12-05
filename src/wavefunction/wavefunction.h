// wavefunction.h - Wavefunction of a curcuma GFN1/GFN2 state file
// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
//
// Claude Generated 2026. Reads the curcuma "curcuma-wavefunction" state file, version 1
// (curcuma docs/WAVEFUNCTION_IO.md, writer xtb_wavefunction_io.cpp), JSON or CBOR. qurcuma parses
// the file itself and needs no curcuma API, so it works with every curcuma it is built against.
//
// What the file holds (all lengths of the basis in Bohr, geometry in Angstrom):
//  - molecule: atomic numbers, geometry, number of valence electrons (GFN: valence only)
//  - scc: Mulliken atomic charges of the converged (or interrupted) SCF
//  - basis: per shell its atom, angular momentum l and the contracted Gaussians fitted to a
//    Slater function (STO-NG). The contraction coefficients already contain the primitive
//    normalisation N = (2a/pi)^(3/4) (4a)^(l/2) / sqrt((2l-1)!!) of x^l exp(-a r^2)
//    (curcuma STO_CGTO.hpp, slater_to_gauss), and orthogonalised shells carry their partner's
//    primitives already appended.
//  - orbitals: restricted MO energies (Eh), occupations (0..2) and coefficients, one array per MO
//    over the spherical AOs in the order s; p: y,z,x; d: m = -2,-1,0,+1,+2.
//
// The evaluation of the orbitals on a grid is in orbitalgrid.h; this file is data and parsing only.
#pragma once

#include <QString>
#include <QStringList>

#include <array>
#include <vector>

namespace wfn {

/// One contracted shell of the basis (Claude Generated 2026).
struct Shell {
    int atom = 0;                       ///< index of the atom carrying the shell
    int l = 0;                          ///< angular momentum: 0 s, 1 p, 2 d
    std::vector<double> exponents;      ///< Gaussian exponents a_k (1/Bohr^2)
    std::vector<double> coefficients;   ///< contraction coefficients incl. primitive normalisation
};

/// Contents of one state file, or of an in-memory result of the same shape (Claude Generated 2026).
struct Wavefunction {
    QString source;                     ///< file path or a label for an in-memory result
    QString method;                     ///< "gfn1" | "gfn2"
    bool converged = false;
    int scfIterations = 0;

    std::vector<int> atomicNumbers;
    QStringList elements;               ///< symbols, same order as atomicNumbers
    std::vector<std::array<double, 3>> positionsAngstrom;
    double electrons = 0.0;             ///< valence electrons as the file states them
    int unpairedElectrons = 0;
    double totalEnergy = 0.0;           ///< Eh; valid only when hasEnergy
    bool hasEnergy = false;

    std::vector<double> atomicCharges;  ///< Mulliken charges (e), one per atom; may be empty

    std::vector<Shell> shells;          ///< empty when the file has no orbitals
    std::vector<double> energies;       ///< MO energies (Eh), ascending
    std::vector<double> occupations;    ///< 0..2 per MO
    std::vector<std::vector<double>> coefficients;  ///< [mo][ao]

    int atomCount() const { return int(atomicNumbers.size()); }
    bool hasOrbitals() const { return !shells.empty() && !coefficients.empty(); }
    /// Number of spherical AOs of the basis (sum of 2l+1 over the shells).
    int aoCount() const;
    /// Index of the highest MO with an occupation above 1 (closed shell HOMO), -1 if none.
    int homoIndex() const;
    /// Sum of the occupations; equals the electron count for a consistent file.
    double occupationSum() const;
};

/// True for a .json/.cbor file that names itself "curcuma-wavefunction" (cheap byte scan).
bool isStateFile(const QString& path);

/// Read a state file (JSON, or CBOR by extension or content). false: reason in @p error.
bool readStateFile(const QString& path, Wavefunction& wf, QString& error);

/// Parse the document bytes of a state file; @p cbor selects the encoding. Used by readStateFile and
/// by callers that hold the document in memory (e.g. an in-process curcuma run).
bool parseStateDocument(const QByteArray& data, bool cbor, Wavefunction& wf, QString& error);

}  // namespace wfn
