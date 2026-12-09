// chargeworker.h - Atomic charges for the "By Charge" colour scheme, off the GUI thread
// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
//
// Claude Generated 2026. Two sources, both computed in process by curcuma for the structure shown:
//  - EEQ: GFN-FF's electronegativity equalisation charges (curcuma EEQSolver, two-phase with the
//    GFN-FF topology; Spicher and Grimme, Angew. Chem. Int. Ed. 59 (2020) 15665)
//  - SQM: Mulliken charges of a converged GFN2-xTB SCF (Bannwarth, Ehlert, Grimme,
//    J. Chem. Theory Comput. 15 (2019) 1652)
// Lives on its own QThread, like NciAnalysisWorker: the simulation thread runs the MD timer and a
// calculation posted there would stall a running simulation. The structure is neutral (charge 0):
// the viewer does not keep a molecular charge.
#pragma once

#include "core/moleculedata.h"

#include <QObject>
#include <QString>
#include <QVector>

#include <atomic>

class ChargeWorker : public QObject
{
    Q_OBJECT
public:
    enum class Source { Eeq = 0, Sqm = 1 };

    struct Request {
        quint64 id = 0;
        Source source = Source::Eeq;
        QVector<moldata::Atom> atoms;   ///< copied: the GUI may edit on while this runs
        int threads = 1;                ///< Claude Generated 2026 - curcuma threads (Calculation panel, resolved)
    };

    explicit ChargeWorker(QObject* parent = nullptr);

    /// GUI thread: requests older than @p id are dropped without computing.
    void supersede(quint64 id) { m_latest = id; }

public slots:
    void compute(ChargeWorker::Request request);

signals:
    void chargesReady(quint64 id, const QVector<float>& charges, qint64 milliseconds);
    void failed(quint64 id, const QString& message);

private:
    std::atomic<quint64> m_latest{ 0 };
};

Q_DECLARE_METATYPE(ChargeWorker::Request)
