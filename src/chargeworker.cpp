// chargeworker.cpp - Atomic charges for the "By Charge" colour scheme, off the GUI thread
// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
//
// Claude Generated 2026.

#include "chargeworker.h"

#include "blasthreads.h"  // Claude Generated 2026
#include "moleculebridge.h"

#include <src/core/energycalculator.h>
#include <src/core/molecule.h>

#include <QElapsedTimer>

#include <exception>

ChargeWorker::ChargeWorker(QObject* parent)
    : QObject(parent)
{
    qRegisterMetaType<ChargeWorker::Request>("ChargeWorker::Request");
}

void ChargeWorker::compute(ChargeWorker::Request request)
{
    if (request.id != m_latest.load())
        return;  // the structure or the source changed again while this one waited
    if (request.atoms.isEmpty()) {
        emit failed(request.id, tr("No structure."));
        return;
    }
    QElapsedTimer timer;
    timer.start();
    // EEQ is GFN-FF's charge model; "gfnff" runs it with the GFN-FF topology. GFN2 needs the SCF.
    const std::string method = request.source == Source::Eeq ? "gfnff" : "gfn2";
    try {
        curcuma::Molecule mol = atomsToMolecule(request.atoms);
        nlohmann::json controller;
        controller["method"] = method;
        controller["gpu"] = "none";
        controller["verbosity"] = 0;
        controller["threads"] = std::max(1, request.threads);
        qurcuma::setComputeThreads(request.threads);  // this worker thread
        EnergyCalculator calc(method, controller);
        calc.setMolecule(mol.getMolInfo());
        calc.CalculateEnergy(false);
        const Vector q = calc.Charges();
        if (q.size() != request.atoms.size()) {
            emit failed(request.id, tr("%1 returned %2 charges for %3 atoms.")
                                        .arg(QString::fromStdString(method)).arg(q.size()).arg(request.atoms.size()));
            return;
        }
        QVector<float> charges(int(q.size()));
        for (int i = 0; i < int(q.size()); ++i)
            charges[i] = float(q(i));
        emit chargesReady(request.id, charges, timer.elapsed());
    } catch (const std::exception& e) {
        emit failed(request.id, tr("%1 failed: %2").arg(QString::fromStdString(method), QString::fromUtf8(e.what())));
    }
}
