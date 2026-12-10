// viewer.cpp — Qt Quick 3D backed MoleculeViewer (renderer migration from Qt3D).
// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
//
// The public API matches the former Qt3D MoleculeViewer exactly; internally the
// scene is a QQuickWidget (src/qml/viewer3d.qml) driven by SceneController.
// Mouse/picking/grab are handled in C++ (eventFilter) and applied to the controller.
// Claude Generated 2026.
#include "view.h"

#include <QQuaternion>

#include "measurements.h"
#include "bonddetect.h"
#include "remote/remotelog.h"

#include "bondeditor.h"
#include "elementdata.h"
#include "widgets/elementpicker.h"  // Claude Generated 2026 - builder element strip
#include "buildtools.h"  // Claude Generated 2026 - valence accounting + auto-H
#include "fragmentlibrary.h"  // Claude Generated 2026 - built-in builder fragments
#include "settings.h"

#include "src/core/elements.h"
#include "forceinjector.h"
#include "performanceoptimizer.h"
#include "ncianalysis.h"
#include "scenecontroller.h"
#include "selectionmanager.h"
#include "xyzparser.h"

#include <QApplication>
#include <QFileInfo>
#include <algorithm>
#include <QActionGroup>
#include <QButtonGroup>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QMenu>
#include <QCursor>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHash>
#include <QIcon>
#include <QImage>
#include <QInputDialog>
#include <QKeyEvent>
#include <QMessageBox>
#include <QSpinBox>
#include <QMouseEvent>
// Offscreen high-resolution image export (QQuickRenderControl + QRhi).
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickGraphicsConfiguration>
#include <QQuickItem>
#include <QQuickRenderControl>
#include <QQuickRenderTarget>
#include <QQuickWindow>
#include <QSGRendererInterface>
#if QT_CONFIG(vulkan) && __has_include(<vulkan/vulkan.h>)
#include <QVulkanInstance>
#endif
#include <rhi/qrhi.h>
#include <QPushButton>
#include <QSet>
#include <QQmlContext>
#include <QQuickView>
#include <QQuickWidget>
#ifdef QURCUMA_HAS_XR
#include "vrsession.h"
#endif
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>

MoleculeViewer::MoleculeViewer(QWidget* parent)
    : QWidget(parent)
{
    m_selectionManager = new SelectionManager(this);
    m_bondEditor = new BondEditor(this);
    m_perfOpt = new PerformanceOptimizer(this);

    m_autoSaveTimer = new QTimer(this);
    m_autoSaveTimer->setSingleShot(true);
    m_autoSaveTimer->setInterval(500);
    connect(m_autoSaveTimer, &QTimer::timeout, this, &MoleculeViewer::onAutoSaveTimer);
    connect(m_bondEditor, &BondEditor::structureChanged, this, &MoleculeViewer::onStructureChanged);

    setupViewer();
    // MeasurementOverlay (Qt3D) is not constructed; the Quick3D port lands in M2.
}

MoleculeViewer::~MoleculeViewer()
{
    // Claude Generated 2026 - Tear down the QML scene before the SceneController it
    // binds to. Both are children of this widget, but m_scene is parented first, so
    // QObject would otherwise destroy it before the QML view; the "controller"
    // context property then goes null while the bindings are still live, and every
    // controller.<prop> binding in viewer3d.qml logs a harmless "Cannot read
    // property ... of null" TypeError on exit. Unloading the QML root here drops
    // those bindings first.
#ifdef QURCUMA_HAS_XR
    // The headset scene binds to m_scene as well (Claude Generated 2026).
    delete m_vr;
    m_vr = nullptr;
#endif
    unloadQmlScene();
}

// Claude Generated 2026 - Drop the QML root (both embedding routes) so the
// "controller" bindings are gone before SceneController is destroyed.
void MoleculeViewer::unloadQmlScene()
{
    if (m_quickWidget)
        m_quickWidget->setSource(QUrl());
    else if (auto* view = qobject_cast<QQuickView*>(m_quickWindow))
        view->setSource(QUrl());
}

// Claude Generated 2026 - Cursor for the 3D viewport. The widget carries the
// cursor in both routes; the native QQuickView additionally needs it on the
// QWindow (QQuickWidget's offscreen window has no platform cursor to set).
void MoleculeViewer::setViewportCursor(Qt::CursorShape shape)
{
    if (m_container)
        m_container->setCursor(shape);
    if (!m_quickWidget && m_quickWindow)
        m_quickWindow->setCursor(shape);
}

void MoleculeViewer::setupViewer()
{
    m_scene = new SceneController(this);

    // Claude Generated 2026 - Embedding route. The 3D scene is a QQuickWidget: a
    // real QWidget that renders through QQuickRenderControl into a texture and is
    // composited like any other widget. The former QQuickView +
    // createWindowContainer() route embeds a NATIVE window, and Qt stacks native
    // windows above every sibling widget. That is what made dock widgets
    // "overlap" the viewer and swallowed clicks: while a dock resizes/animates,
    // while the tab bar of a tabified group rebuilds, or on Wayland in general,
    // the native window covered the dock panels and took the mouse events meant
    // for them (see the QWidget::createWindowContainer stacking-order note).
    //
    // QURCUMA_NATIVE_VIEWPORT=1 restores the native route (threaded render loop,
    // frameSwapped) for A/B comparison on a GPU where QQuickWidget misbehaves.
    const QUrl sceneUrl(QStringLiteral("qrc:/qml/src/qml/viewer3d.qml"));
    if (qEnvironmentVariableIntValue("QURCUMA_NATIVE_VIEWPORT") == 1) {
        auto* view = new QQuickView();
        view->setResizeMode(QQuickView::SizeRootObjectToView);
        view->rootContext()->setContextProperty(QStringLiteral("controller"), m_scene);
        view->setSource(sceneUrl);
        if (view->status() == QQuickView::Error) {
            for (const QQmlError& e : view->errors())
                qWarning() << "viewer3d.qml:" << e.toString();
        }
        m_quickWindow = view;
        m_container = QWidget::createWindowContainer(view, this);
        qInfo("qurcuma: native window-container viewport (QURCUMA_NATIVE_VIEWPORT=1)");
    } else {
        m_quickWidget = new QQuickWidget(this);
        m_quickWidget->setResizeMode(QQuickWidget::SizeRootObjectToView);
        m_quickWidget->rootContext()->setContextProperty(QStringLiteral("controller"), m_scene);
        m_quickWidget->setSource(sceneUrl);
        if (m_quickWidget->status() == QQuickWidget::Error) {
            for (const QQmlError& e : m_quickWidget->errors())
                qWarning() << "viewer3d.qml:" << e.toString();
        }
        m_quickWindow = m_quickWidget->quickWindow();
        m_container = m_quickWidget;
    }
    m_container->setMouseTracking(true);
    m_container->setFocusPolicy(Qt::StrongFocus);

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    setupControlPanel();
    layout->addWidget(m_controlPanel);
    layout->addWidget(m_container);

    applyAppearanceToController();

    // Mouse/wheel/key events arrive on the QQuickWindow: directly for the native
    // route, and re-sent by QQuickWidget to its offscreen window for the widget
    // route (QCoreApplication::sendEvent runs the event filters either way).
    m_quickWindow->installEventFilter(this);
}

void MoleculeViewer::applyAppearanceToController()
{
    if (!m_scene)
        return;
    m_scene->setBackgroundColor(m_backgroundColor);
    m_scene->setRenderingMode(static_cast<int>(m_renderingMode));
    m_scene->setColorScheme(static_cast<int>(m_colorScheme));
    m_scene->setAtomScaleFactor(m_atomScaleFactor);
    m_scene->setBondThickness(m_bondThickness);
    m_scene->setAtomTransparency(m_atomTransparency);
    m_scene->setSsao(m_ssaoEnabled, m_ssaoIntensity);
    m_scene->setBloom(m_bloomEnabled);
    m_scene->setHdr(m_hdrEnabled);
    m_scene->setExposure(m_exposure);
    m_scene->setFog(m_fogEnabled, m_fogIntensity);
    m_scene->setFogDistance(m_fogDistance);
    for (int i = 0; i < 4; ++i)
        m_scene->setCornerLight(i, m_cornerLightEnabled[i]);
    pushVisibilityToScene();
}

// ---------------------------------------------------------------------------
// Mouse interaction (drives the SceneController transform / grab)
// ---------------------------------------------------------------------------
bool MoleculeViewer::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_quickWindow) {
        switch (event->type()) {
        case QEvent::MouseButtonPress: {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton) {
                m_leftMousePressed = true;
                m_lastMousePos = me->position().toPoint();
                m_leftPressPos = m_lastMousePos;
                m_leftDragged = false;
                m_movingSelection = false;
                m_rubberBanding = false;
                m_emptyPressPending = false;
                m_holdPressConsumed = false;
                // Claude Generated (Dec 2026) - hold gesture, in every mode and during a run (no grab starts):
                // the atom under the cursor (drawn sphere), else the bond within a few pixels. A gesture on
                // empty space falls through to the mode's own press handling.
                if (isHoldGesture(me->modifiers()) && !m_carryActive && m_scene && m_container) {
                    const float w = m_container->width(), h = m_container->height();
                    const int atom = m_scene->pickAtomDrawn(m_lastMousePos.x(), m_lastMousePos.y(), w, h);
                    const QPair<int, int> bond = atom < 0 ? m_scene->pickBond(m_lastMousePos.x(), m_lastMousePos.y(), w, h)
                                                          : QPair<int, int>(-1, -1);
                    if (atom >= 0 || bond.first >= 0) {
                        m_holdPressConsumed = true;
                        if (atom >= 0)
                            emit holdAtomToggleRequested(atom);
                        else
                            emit holdBondToggleRequested(bond.first, bond.second);
                        return true;
                    }
                }
                if (editMode() && !m_simulationActive) {
                    // Edit mode: press on a selected/picked atom starts a move; press on
                    // empty space clears selection on release (a plain click) or rotates.
                    const int picked = pickAtomAtScreenPos(m_lastMousePos);
                    const bool append = me->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier);
                    if (picked >= 0) {
                        if (!m_selectedAtoms.contains(picked))
                            selectAtom(picked, append);
                        m_movingSelection = true;
                        m_moveSnapshotTaken = false;  // snapshot lazily on first drag
                        m_moveRefLocal = selectionCentroidLocal();
                        m_dragAnchorGlobal = me->globalPosition().toPoint();  // cursor-lock pin
                        setViewportCursor(Qt::ClosedHandCursor);
                    } else if (append) {
                        // Ctrl/Shift + drag on empty space = rubber-band (box) select.
                        m_rubberBanding = true;
                        m_rubberStart = m_lastMousePos;
                        if (m_scene)
                            m_scene->setRubberBand(QRectF(m_rubberStart, m_rubberStart), true);
                    } else {
                        m_emptyPressPending = true;  // plain click clears; plain drag rotates
                    }
                    return true;
                }
                if (buildMode() && !m_simulationActive) {
                    // Claude Generated 2026 - A carried fragment is dropped by the
                    // click (Shift held: drop a copy and keep carrying, Anno-style).
                    // The matching release must then do nothing, or it would count
                    // as a fresh click and place an extra atom on top of the drop.
                    if (m_carryActive) {
                        dropFragmentCarry(me->modifiers() & Qt::ShiftModifier);
                        m_buildPressConsumed = true;
                        return true;
                    }
                    // Build mode: remember the atom under the
                    // press. A drag from it moves it live (or bonds when released on
                    // another atom); a press on empty space stays a rotate-drag, and a
                    // plain click places a new atom on release. Ctrl+drag is pure
                    // navigation (rotate) even when the press hits an atom.
                    m_buildNavDrag = (me->modifiers() & Qt::ControlModifier) || m_spaceNavHeld;
                    m_buildDragFrom = m_buildNavDrag ? -1 : pickAtomAtScreenPos(m_lastMousePos);
                    m_buildDragMoved = false;
                    if (m_buildDragFrom >= 0 && m_currentFrame < m_trajectoryAtoms.size()
                        && m_buildDragFrom < m_trajectoryAtoms[m_currentFrame].size())
                        m_buildDragStartPos = m_trajectoryAtoms[m_currentFrame][m_buildDragFrom].position;
                    return true;
                }
                {
                    const int picked = pickAtomAtScreenPos(m_lastMousePos);
                    if (m_simulationActive && picked >= 0) {
                        m_grabbedAtom = picked;
                        setViewportCursor(Qt::ClosedHandCursor);
                    } else if (picked < 0 && m_bondEditMode == 0 && m_measurementMode == 0
                        && (me->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier))) {
                        // Claude Generated (Dec 2026) - Ctrl/Shift + drag on empty space = box select, also in
                        // view mode and while a simulation runs (as in Edit mode); a click without drag
                        // keeps the selection (release below).
                        m_rubberBanding = true;
                        m_rubberStart = m_lastMousePos;
                        if (m_scene)
                            m_scene->setRubberBand(QRectF(m_rubberStart, m_rubberStart), true);
                    }
                }
                return true;
            } else if (me->button() == Qt::RightButton) {
                m_rightMousePressed = true;
                m_lastMousePos = me->position().toPoint();
                m_rightPressPos = m_lastMousePos;
                m_rightDragged = false;
                return true;
            } else if (me->button() == Qt::MiddleButton) {
                // Claude Generated 2026 - Build mode: middle-click on an atom
                // attaches a bonded atom of the current element; middle-click on
                // empty space keeps the usual view reset.
                if (buildMode() && !m_simulationActive) {
                    const int picked = pickAtomAtScreenPos(me->position().toPoint());
                    if (picked >= 0) {
                        buildAttachAtom(picked);
                        return true;
                    }
                }
                resetView();
                return true;
            }
            break;
        }
        case QEvent::MouseButtonRelease: {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton) {
                m_leftMousePressed = false;
                if (m_holdPressConsumed) {  // Claude Generated (Dec 2026): the press toggled a hold
                    m_holdPressConsumed = false;
                    return true;
                }
                if (m_rubberBanding && !editMode()) {
                    // Claude Generated (Dec 2026) - view-mode box select (Edit mode has its own below).
                    m_rubberBanding = false;
                    if (m_scene) {
                        if (m_leftDragged) {
                            const QRectF r = QRectF(m_rubberStart, me->position().toPoint()).normalized();
                            const float w = m_container ? m_container->width() : 1.0f;
                            const float h = m_container ? m_container->height() : 1.0f;
                            const QVector<int> hits = m_scene->atomsInScreenRect(r, w, h);
                            if (!hits.isEmpty())
                                selectAtoms(hits, /*append=*/true);
                        }
                        m_scene->setRubberBand(QRectF(), false);
                    }
                    return true;
                }
                if (editMode() && !m_simulationActive) {
                    setViewportCursor(Qt::ArrowCursor);
                    if (m_rubberBanding) {
                        m_rubberBanding = false;
                        if (m_scene) {
                            const QRectF r = QRectF(m_rubberStart, me->position().toPoint()).normalized();
                            const float w = m_container ? m_container->width() : 1.0f;
                            const float h = m_container ? m_container->height() : 1.0f;
                            const QVector<int> hits = m_scene->atomsInScreenRect(r, w, h);
                            if (!hits.isEmpty())
                                selectAtoms(hits, /*append=*/true);  // box-select adds
                            m_scene->setRubberBand(QRectF(), false);
                        }
                        computeCollisions();
                        m_emptyPressPending = false;
                        return true;
                    }
                    if (m_movingSelection) {
                        m_movingSelection = false;
                        if (m_leftDragged)
                            finalizeEdit();  // re-detect bonds + recheck clashes after a move
                    } else if (m_emptyPressPending && !m_leftDragged) {
                        clearSelection();      // plain click on empty space
                        computeCollisions();
                    }
                    m_emptyPressPending = false;
                    return true;
                }
                if (buildMode() && !m_simulationActive) {
                    // Claude Generated 2026 - Build mode gestures resolve on release.
                    if (m_buildPressConsumed) {
                        m_buildPressConsumed = false;  // the press was a carry drop
                        return true;
                    }
                    const QPoint pos = me->position().toPoint();
                    const int from = m_buildDragFrom;
                    m_buildDragFrom = -1;
                    const int forcedOrder = m_buildForcedOrder;  // survives the clear below
                    const int previewTarget = m_buildPreviewB;   // commit what is shown
                    clearBuildBondPreview();  // release commits via buildBond below
                    if (m_buildNavDrag) {
                        m_buildNavDrag = false;  // Ctrl+drag was pure navigation
                        return true;
                    }
                    if (from >= 0) {
                        if (!m_leftDragged) {
                            // Click on an atom: change it to the current element
                            // (attach = middle-click, delete = right-click).
                            QVector<Atom>& atoms = m_trajectoryAtoms[m_currentFrame];
                            if (from < atoms.size() && atoms[from].element != m_buildElement) {
                                requestBuildSnapshot();
                                setAtomInCurrentFrame(from, m_buildElement, atoms[from].position);
                            }
                        } else if (m_currentFrame < m_trajectoryAtoms.size()
                            && from < m_trajectoryAtoms[m_currentFrame].size()) {
                            QVector<Atom>& atoms = m_trajectoryAtoms[m_currentFrame];
                            if (m_scene)
                                m_scene->setHoverAtom(-1);
                            // Proximity target = form the previewed bond, atom stays
                            // where it was pulled. Cursor directly on an already
                            // bonded neighbour = cycle that bond's order (a gesture,
                            // not a move: the atom returns to its start).
                            const int proximity = (previewTarget >= 0)
                                ? previewTarget
                                : nearestBondableAtom(from);
                            const int picked = pickAtomAtScreenPos(pos, /*excludeIndex=*/from);
                            if (proximity >= 0) {
                                const float d = (atoms[proximity].position
                                    - atoms[from].position)
                                                    .length();
                                buildBond(from, proximity,
                                    forcedOrder > 0 ? forcedOrder
                                                    : build::bondOrderFromDistance(
                                                          atoms[from].element,
                                                          atoms[proximity].element, d));
                            } else if (picked >= 0) {
                                atoms[from].position = m_buildDragStartPos;
                                buildBond(from, picked);  // existing bond -> cycle order
                            } else if (m_buildDragMoved) {
                                // The move already happened live — finish with the
                                // usual notifications. Bonds stay as drawn; the
                                // builder never re-detects topology on a move.
                                syncSceneToController(m_currentFrame, false, false);
                                computeCollisions();
                                onStructureChanged();
                                emit moleculeUpdated(atoms, getCurrentFrameBonds());
                            }
                        }
                        m_buildDragMoved = false;
                    } else if (!m_leftDragged) {
                        placeAtomAtScreen(pos);          // click on empty space: place
                    }
                    return true;
                }
                if (m_grabbedAtom >= 0) {
                    m_grabbedAtom = -1;
                    emit atomGrabReleased(kMouseGrabSource);
                    if (m_scene) m_scene->setForceArrows({}); // clear arrows on release
                    Qt::CursorShape shape = m_simulationActive ? Qt::SizeAllCursor : Qt::ArrowCursor;
                    setViewportCursor(shape);
                } else if (!m_leftDragged) {
                    // A click (no drag): select / measure / bond-edit by mode.
                    const int picked = pickAtomAtScreenPos(me->position().toPoint());
                    const bool append = me->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier);
                    if (picked < 0) {
                        if (!append)
                            clearSelection();
                    } else if (m_bondEditMode != 0) {
                        // Accumulate an atom pair, then apply the edit.
                        selectAtom(picked, /*append=*/true);
                        if (m_selectedAtoms.size() >= 2) {
                            performBondEdit(m_selectedAtoms[0], m_selectedAtoms[1]);
                            clearSelection();
                        }
                    } else if (m_measurementMode != 0) {
                        // Click marks an atom; clicking a marked atom de-marks it. Type is
                        // auto-detected from the count (2/3/4); a 5th new pick restarts.
                        if (m_selectedAtoms.contains(picked)) {
                            m_selectedAtoms.removeAll(picked);
                        } else {
                            if (m_selectedAtoms.size() >= 4)
                                m_selectedAtoms.clear();
                            m_selectedAtoms.append(picked);
                        }
                        if (m_selectionManager) {
                            m_selectionManager->clearSelection();
                            for (int a : m_selectedAtoms)
                                m_selectionManager->selectAtom(a, true);
                        }
                        if (m_scene)
                            m_scene->setSelection(m_selectedAtoms);
                        emit selectionChanged(m_selectedAtoms);
                        updateMeasurement();
                    } else {
                        selectAtom(picked, append);
                    }
                }
                return true;
            } else if (me->button() == Qt::RightButton) {
                m_rightMousePressed = false;
                // Claude Generated 2026 - Right-click (no pan-drag): in Build mode
                // on an atom it deletes that atom; otherwise it opens the shared
                // display context menu (deselect lives there and on Esc).
                if (!m_rightDragged) {
                    if (buildMode() && !m_simulationActive && m_carryActive) {
                        cancelFragmentCarry();  // right-click aborts the carry
                        return true;
                    }
                    const int picked = pickAtomAtScreenPos(me->position().toPoint());
                    if (buildMode() && !m_simulationActive && picked >= 0) {
                        selectAtoms({ picked }, /*append=*/false);
                        deleteSelection();
                        return true;
                    }
                    emit contextMenuRequested(me->globalPosition().toPoint(), picked);
                }
                return true;
            }
            break;
        }
        case QEvent::MouseMove: {
            auto* me = static_cast<QMouseEvent*>(event);
            QPoint pos = me->position().toPoint();
            // Claude Generated 2026 - Recover from lost release events (button let
            // go outside the view / over a popup): trust the event's live button
            // state, otherwise the viewer is stuck rotating with no button down.
            if (m_leftMousePressed && !(me->buttons() & Qt::LeftButton)) {
                m_leftMousePressed = false;
                m_movingSelection = false;
                m_rubberBanding = false;
                m_buildNavDrag = false;
                m_buildDragFrom = -1;
                m_buildDragMoved = false;
                clearBuildBondPreview();
                if (m_scene)
                    m_scene->setRubberBand(QRectF(), false);
            }
            if (m_rightMousePressed && !(me->buttons() & Qt::RightButton))
                m_rightMousePressed = false;
            if (editMode() && !m_simulationActive && m_leftMousePressed && m_movingSelection) {
                const QPoint d = pos - m_lastMousePos;
                if (d.isNull())
                    return true;  // absorbs the synthetic move from a cursor-lock warp
                if ((pos - m_leftPressPos).manhattanLength() > 3)
                    m_leftDragged = true;
                if (m_leftDragged && !m_moveSnapshotTaken) {
                    emit editSnapshotRequested(tr("Before move"));  // pre-move state for undo
                    m_moveSnapshotTaken = true;
                }
                const bool depth = me->modifiers() & Qt::ShiftModifier;
                if (m_scene) {
                    const float w = m_container ? m_container->width() : 1.0f;
                    const float h = m_container ? m_container->height() : 1.0f;
                    const QVector3D delta = depth
                        ? m_scene->screenDragToModelDelta(0, 0, d.y(), m_moveRefLocal, w, h)
                        : m_scene->screenDragToModelDelta(d.x(), d.y(), 0, m_moveRefLocal, w, h);
                    moveSelection(delta);
                    m_moveRefLocal = selectionCentroidLocal();  // keep depth scale current
                }
                if (m_dragCursorLock) {
                    // Pin the cursor at the press point: warp it back so the drag never
                    // runs off-screen and motion is relative (the zero-delta guard above
                    // absorbs the synthetic move this warp generates).
                    QCursor::setPos(m_dragAnchorGlobal);
                    m_lastMousePos = m_leftPressPos;
                } else {
                    m_lastMousePos = pos;
                }
                return true;
            }
            if (m_leftMousePressed && m_holdPressConsumed)
                return true;  // Claude Generated (Dec 2026): a hold click does not rotate
            if (m_leftMousePressed && m_rubberBanding) {  // Edit mode and (Dec 2026) view mode
                m_leftDragged = true;
                if (m_scene)
                    m_scene->setRubberBand(QRectF(m_rubberStart, pos).normalized(), true);
                m_lastMousePos = pos;
                return true;
            }
            if (buildMode() && !m_simulationActive && m_leftMousePressed && m_buildDragFrom >= 0) {
                // Claude Generated 2026 - Live drag feedback: the atom ALWAYS
                // follows the cursor (the mouse never loses it). Bond intent is
                // proximity-based: as soon as the pulled atom comes within forming
                // distance of an atom it is not yet bonded to, that atom lights up
                // and the resulting bond appears as a REAL preview bond; release
                // commits atom position and bond exactly as shown.
                if ((pos - m_leftPressPos).manhattanLength() > kBuildDragThresholdPx)
                    m_leftDragged = true;
                if (m_leftDragged && m_scene && m_container
                    && m_currentFrame < m_trajectoryAtoms.size()
                    && m_buildDragFrom < m_trajectoryAtoms[m_currentFrame].size()) {
                    QVector<Atom>& atoms = m_trajectoryAtoms[m_currentFrame];
                    if (!m_buildDragMoved)
                        requestBuildSnapshot();  // before the first live displacement
                    // Shift+drag = depth (toward/away from the viewer), like the
                    // Edit mode convention; plain drag follows the cursor in the
                    // plane of the atom's CURRENT depth (a depth move sticks).
                    if (me->modifiers() & Qt::ShiftModifier) {
                        const QPoint d = pos - m_lastMousePos;
                        atoms[m_buildDragFrom].position += m_scene->screenDragToModelDelta(
                            0, 0, d.y(), atoms[m_buildDragFrom].position,
                            m_container->width(), m_container->height());
                    } else {
                        atoms[m_buildDragFrom].position = m_scene->screenToModelPoint(
                            pos.x(), pos.y(), atoms[m_buildDragFrom].position,
                            m_container->width(), m_container->height());
                    }
                    // Sticky preview target (same reasoning as the carry preview:
                    // near-equidistant candidates must not flip per mouse move).
                    int target = -1;
                    if (m_buildPreviewB >= 0 && m_buildPreviewB < atoms.size()) {
                        const float d = (atoms[m_buildPreviewB].position
                            - atoms[m_buildDragFrom].position)
                                            .length();
                        const float keep = (elem::covalentRadius(atoms[m_buildDragFrom].element)
                                               + elem::covalentRadius(atoms[m_buildPreviewB].element))
                            * kBuildBondFormFactor * 1.15f;
                        if (d < keep)
                            target = m_buildPreviewB;
                    }
                    if (target < 0)
                        target = nearestBondableAtom(m_buildDragFrom);
                    if (target >= 0) {
                        m_scene->setHoverAtom(target);
                        // The preview shows the bond order the current distance
                        // implies (pull closer = double/triple), updated live.
                        const float d = (atoms[target].position
                            - atoms[m_buildDragFrom].position)
                                            .length();
                        const int order = (m_buildForcedOrder > 0)
                            ? m_buildForcedOrder
                            : build::bondOrderFromDistance(
                                  atoms[m_buildDragFrom].element, atoms[target].element, d);
                        if (target != m_buildPreviewB) {
                            clearBuildBondPreview();
                            if (m_currentFrame >= m_trajectoryBonds.size())
                                m_trajectoryBonds.resize(m_currentFrame + 1);
                            m_trajectoryBonds[m_currentFrame].append({ m_buildDragFrom, target, order });
                            m_buildPreviewA = m_buildDragFrom;
                            m_buildPreviewB = target;
                            pushBondsToScene();
                        } else {
                            QVector<Bond>& bonds = m_trajectoryBonds[m_currentFrame];
                            for (int i = bonds.size() - 1; i >= 0; --i)
                                if ((bonds[i].atom1 == m_buildPreviewA && bonds[i].atom2 == m_buildPreviewB)
                                    || (bonds[i].atom1 == m_buildPreviewB && bonds[i].atom2 == m_buildPreviewA)) {
                                    if (bonds[i].bondOrder != order) {
                                        bonds[i].bondOrder = order;
                                        pushBondsToScene();
                                    }
                                    break;
                                }
                        }
                    } else {
                        clearBuildBondPreview();
                        // Cursor directly on a bonded neighbour = order-cycle intent.
                        const int picked = pickAtomAtScreenPos(pos, m_buildDragFrom);
                        m_scene->setHoverAtom(picked);
                    }
                    m_buildDragMoved = true;
                    syncSceneToController(m_currentFrame, /*resetCamera=*/false, /*fullRebuild=*/false);
                }
                m_lastMousePos = pos;
                return true;
            }
            if (m_grabbedAtom >= 0 && m_leftMousePressed) {
                m_lastMousePos = pos;
                QVector3D modelLocalForce = computeGrabForce(pos, m_grabbedAtom);
                // curcuma adds force to the gradient; accel = -gradient, so negate
                // to make the atom follow the cursor.
                emit atomForceRequested(kMouseGrabSource, m_grabbedAtom, -modelLocalForce, m_grabAlpha, m_grabMaxShells);
                updateForceVectors();
                return true;
            }
            if (m_leftMousePressed) {
                // Claude Generated 2026 - In Build mode a click must survive small
                // hand jitter: larger drag threshold, and no rotation below it (a
                // sub-threshold move would otherwise nudge the view AND the release
                // still needs to count as a click that places an atom).
                const int threshold = buildMode() ? kBuildDragThresholdPx : 3;
                if ((pos - m_leftPressPos).manhattanLength() > threshold)
                    m_leftDragged = true;
                if (!buildMode() || m_leftDragged)
                    handleMouseRotation(pos);
                m_lastMousePos = pos;
                return true;
            } else if (m_rightMousePressed) {
                if ((pos - m_rightPressPos).manhattanLength() > 3)
                    m_rightDragged = true;
                handleMousePan(pos);
                m_lastMousePos = pos;
                return true;
            }
            // Claude Generated 2026 - A carried fragment follows the mouse.
            if (buildMode() && !m_simulationActive && m_carryActive) {
                updateFragmentCarry(pos);
                return true;
            }
            updateHoldHover(pos, me->modifiers());  // Claude Generated (Dec 2026)
            // No button: hover feedback — highlight the atom under the cursor.
            {
                const int hov = pickAtomAtScreenPos(pos);
                if (m_scene)
                    m_scene->setHoverAtom(hov);
                const Qt::CursorShape shape = (hov >= 0 || m_holdHoverB1 >= 0)  // (Dec 2026) bond under a hold gesture
                    ? Qt::PointingHandCursor
                    : (m_simulationActive ? Qt::SizeAllCursor : Qt::ArrowCursor);
                setViewportCursor(shape);
            }
            break;
        }
        case QEvent::MouseButtonDblClick: {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton && buildMode() && !m_simulationActive) {
                // Claude Generated 2026 - While carrying, the double-click's second
                // press drops just like a normal press (rapid Shift+click series).
                if (m_carryActive) {
                    dropFragmentCarry(me->modifiers() & Qt::ShiftModifier);
                    m_buildPressConsumed = true;
                    return true;
                }
                // A double-click replaces the second press
                // with this event; treat it like a press so the follow-up release
                // doesn't run with stale state and place a second stacked atom.
                m_leftMousePressed = true;
                m_lastMousePos = me->position().toPoint();
                m_leftPressPos = m_lastMousePos;
                m_leftDragged = false;
                m_buildNavDrag = me->modifiers() & Qt::ControlModifier;
                m_buildDragFrom = m_buildNavDrag ? -1 : pickAtomAtScreenPos(m_lastMousePos);
                m_buildDragMoved = false;
                if (m_buildDragFrom >= 0 && m_currentFrame < m_trajectoryAtoms.size()
                    && m_buildDragFrom < m_trajectoryAtoms[m_currentFrame].size())
                    m_buildDragStartPos = m_trajectoryAtoms[m_currentFrame][m_buildDragFrom].position;
                return true;
            }
            if (me->button() == Qt::LeftButton && editMode() && !m_simulationActive) {
                // Double-click selects the whole connected molecule (fragment).
                const int picked = pickAtomAtScreenPos(me->position().toPoint());
                const bool append = me->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier);
                if (picked >= 0) {
                    selectFragment(picked, append);
                    m_movingSelection = false;  // a subsequent press starts the move
                    m_moveRefLocal = selectionCentroidLocal();
                    computeCollisions();
                }
                return true;
            }
            break;
        }
        case QEvent::Wheel: {
            auto* we = static_cast<QWheelEvent*>(event);
            handleMouseZoom(we->angleDelta().y());
            return true;
        }
        case QEvent::KeyPress: {
            // Claude Generated 2026 - Held Space = navigation override in Build
            // mode (Photoshop pattern); the playback Space only exists for
            // multi-frame files and is consumed by MainWindow's filter first.
            auto* ke = static_cast<QKeyEvent*>(event);
            if (buildMode() && ke->key() == Qt::Key_Space) {
                if (!ke->isAutoRepeat())
                    m_spaceNavHeld = true;
                return true;
            }
            break;
        }
        case QEvent::KeyRelease: {
            auto* ke = static_cast<QKeyEvent*>(event);
            if (buildMode() && ke->key() == Qt::Key_Space) {
                if (!ke->isAutoRepeat())
                    m_spaceNavHeld = false;
                return true;
            }
            break;
        }
        case QEvent::FocusOut:
            m_spaceNavHeld = false;  // never leave the override stuck
            break;
        case QEvent::Leave: {
            if (m_scene)
                m_scene->setHoverAtom(-1); // drop hover highlight when leaving the view
            if (m_grabbedAtom < 0) {
                Qt::CursorShape shape = m_simulationActive ? Qt::SizeAllCursor : Qt::ArrowCursor;
                setViewportCursor(shape);
            }
            break;
        }
        default:
            break;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void MoleculeViewer::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
}

void MoleculeViewer::handleMouseRotation(const QPoint& currentPos)
{
    const QPoint delta = currentPos - m_lastMousePos;
    const float sens = 0.5f;
    applyModelRotation(delta.x() * sens, -delta.y() * sens);
}

// Claude Generated 2026 - incremental model rotation about the view axes (right=+X,
// up=+Y). Used by mouse drag and by keyboard rotation in Edit mode (regains the depth
// degree of freedom that a 2D in-plane move alone cannot reach).
void MoleculeViewer::applyModelRotation(float horizDeg, float vertDeg, float rollDeg)
{
    if (!m_scene)
        return;
    const QQuaternion horiz = QQuaternion::fromAxisAndAngle(QVector3D(0, 1, 0), horizDeg);
    const QQuaternion vert = QQuaternion::fromAxisAndAngle(QVector3D(1, 0, 0), vertDeg);
    const QQuaternion roll = QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), rollDeg);
    m_modelRotation = (horiz * vert * roll) * m_modelRotation;
    m_modelRotation.normalize();
    m_scene->setRootRotation(m_modelRotation);
}

// Claude Generated 2026 - WASD/QE scene rotation (W/S pitch, A/D yaw, Q/E roll). With
// @p nudge (Shift) in Edit mode, the same keys translate the selection in the view
// plane (Q/E = depth). Called from MainWindow's app-level key filter so it works no
// matter which widget has focus.
void MoleculeViewer::rotateSceneByKey(int key, bool nudge)
{
    if (nudge && editMode() && !m_selectedAtoms.isEmpty() && m_scene) {
        QVector3D worldStep;
        switch (key) {
        case Qt::Key_W: worldStep = QVector3D(0, kNudgeStep, 0); break;
        case Qt::Key_S: worldStep = QVector3D(0, -kNudgeStep, 0); break;
        case Qt::Key_A: worldStep = QVector3D(-kNudgeStep, 0, 0); break;
        case Qt::Key_D: worldStep = QVector3D(kNudgeStep, 0, 0); break;
        case Qt::Key_Q: worldStep = QVector3D(0, 0, kNudgeStep); break;   // toward viewer
        case Qt::Key_E: worldStep = QVector3D(0, 0, -kNudgeStep); break;
        default: return;
        }
        requestCoalescedSnapshot(tr("Before nudge"));  // Claude Generated 2026
        moveSelection(m_scene->rootRotation().inverted().rotatedVector(worldStep));
        return;
    }
    constexpr float step = 12.0f;  // degrees per keypress
    switch (key) {
    case Qt::Key_A: applyModelRotation(-step, 0, 0); break;  // yaw left
    case Qt::Key_D: applyModelRotation(step, 0, 0); break;   // yaw right
    case Qt::Key_W: applyModelRotation(0, step, 0); break;   // pitch up
    case Qt::Key_S: applyModelRotation(0, -step, 0); break;  // pitch down
    case Qt::Key_Q: applyModelRotation(0, 0, step); break;   // roll (swapped with E, operator 2026-09-27)
    case Qt::Key_E: applyModelRotation(0, 0, -step); break;  // roll the other way
    default: break;
    }
}

void MoleculeViewer::handleMousePan(const QPoint& currentPos)
{
    if (!m_scene)
        return;
    const QPoint delta = currentPos - m_lastMousePos;
    const float sens = m_scene->cameraDistance() * 0.005f;
    // right=+X, up=+Y; screen Y is down so +delta.y moves content down -> camera up.
    const QVector3D panDelta(-delta.x() * sens, delta.y() * sens, 0.0f);
    m_scene->setPan(m_scene->pan() + panDelta);
}

void MoleculeViewer::handleMouseZoom(int delta)
{
    if (!m_scene)
        return;
    const float factor = (delta > 0) ? 0.9f : 1.1f;
    m_scene->setCameraDistance(m_scene->cameraDistance() * factor);
}

// Claude Generated (Dec 2026) - with Alt held, report what a hold click would hit (MainWindow shows it in
// the status bar); without Alt, report "nothing" once.
void MoleculeViewer::updateHoldHover(const QPoint& pos, Qt::KeyboardModifiers mods)
{
    int atom = -1;
    QPair<int, int> bond(-1, -1);
    if (isHoldGesture(mods) && m_scene && m_container) {
        const float w = m_container->width(), h = m_container->height();
        atom = m_scene->pickAtomDrawn(pos.x(), pos.y(), w, h);
        if (atom < 0)
            bond = m_scene->pickBond(pos.x(), pos.y(), w, h);
    }
    if (atom == m_holdHoverAtom && bond.first == m_holdHoverB1 && bond.second == m_holdHoverB2)
        return;
    m_holdHoverAtom = atom;
    m_holdHoverB1 = bond.first;
    m_holdHoverB2 = bond.second;
    emit holdHoverChanged(atom, bond.first, bond.second);
}

int MoleculeViewer::pickAtomAtScreenPos(const QPoint& screenPos, int excludeIndex) const
{
    if (!m_scene || !m_container)
        return -1;
    return m_scene->pickAtom(screenPos.x(), screenPos.y(),
        m_container->width(), m_container->height(), excludeIndex);
}

QVector3D MoleculeViewer::computeGrabForce(const QPoint& mousePos, int atomIndex) const
{
    if (!m_scene || !m_container)
        return QVector3D();
    return m_scene->computeGrabForce(mousePos.x(), mousePos.y(), atomIndex,
        m_container->width(), m_container->height(), m_grabStrength);
}

QVector3D MoleculeViewer::modelToWorld(const QVector3D& localPos) const
{
    return m_scene ? m_scene->modelToWorld(localPos) : localPos;
}

// ---------------------------------------------------------------------------
// Force-vector overlay (opt-in)
// ---------------------------------------------------------------------------
void MoleculeViewer::setForceVectorsVisible(bool on)
{
    m_forceVectorsVisible = on;
    if (m_scene)
        m_scene->setForceVectorsVisible(on);
    if (on)
        updateForceVectors();
}

// ---------------------------------------------------------------------------
// Confinement-wall overlay (curcuma harmonic walls, driven by Simulation config)
// ---------------------------------------------------------------------------
// Claude Generated 2026 - The wireframe is shown only when both the config has
// walls enabled AND the Display-panel override is on. Geometry is built in
// intrinsic atom coordinates and lives under moleculeRoot (rotates with the
// molecule). curcuma auto-sizes walls when rect bounds or radius are 0; those
// auto-sized values are not exposed back, so we only draw explicit (non-zero)
// bounds/radius — silent otherwise, never wrong geometry.
void MoleculeViewer::setConfinementBox(bool on, int type,
    const QVector3D& min, const QVector3D& max, float radius)
{
    m_wallEnabled = on;
    m_wallType = type;
    m_wallMin = min;
    m_wallMax = max;
    m_wallRadius = radius;
    applyWallVisibility();
}

void MoleculeViewer::setWallVisibleOverride(bool on)
{
    m_wallVisibleOverride = on;
    applyWallVisibility();
}

// Claude Generated 2026 - Forward the Display-panel opacity slider to the
// scene controller (the QML material binds to controller.wallOpacity).
void MoleculeViewer::setWallOpacity(qreal opacity)
{
    if (m_scene)
        m_scene->setWallOpacity(opacity);
}

qreal MoleculeViewer::getWallOpacity() const
{
    return m_scene ? m_scene->wallOpacity() : 1.0;
}

void MoleculeViewer::setWallPotentialViz(bool enabled)
{
    m_potVizEnabled = enabled;
    if (m_scene)
        m_scene->setWallPotentialViz(enabled, m_wallHarmonic, m_wallTemp, m_wallBeta);
}

void MoleculeViewer::setWallPotentialParams(int potential, double wallTemp, float wallBeta)
{
    const bool harmonic = (potential == 0);
    const bool hasPotential = (potential != 2);
    m_wallHarmonic = harmonic;
    m_wallTemp = wallTemp;
    m_wallBeta = wallBeta;
    // A periodic container exerts no force, so there is nothing to visualise: draw
    // neither the iso-potential shells nor the force arrows for it, whatever the
    // Display panel's toggles say. Claude Generated 2026.
    if (m_scene)
        m_scene->setWallPotentialViz(m_potVizEnabled && hasPotential, harmonic, wallTemp, wallBeta);
}

void MoleculeViewer::setWallVectorField(bool enabled, int resolution)
{
    m_potArrowsEnabled = enabled;
    m_potArrowResolution = resolution;
    if (m_scene)
        m_scene->setWallVectorField(enabled, resolution);
}

// ---- Non-covalent interaction overlay (Claude Generated 2026) ----
//
// The geometric source is recomputed for every frame: its candidate loops are
// restricted to donor-bound hydrogens and to Cl/Br/I, so a default pass costs less
// than the bond detection the viewer already pays for on each live frame. The two
// calculated sources (GFN-FF parameters, population analysis) are pushed in from
// the analysis worker and are never triggered by a frame change - only their
// geometry is re-fitted, so the contact list stays the one that was calculated.

void MoleculeViewer::setNciSource(int source)
{
    if (m_nciSource == source)
        return;
    m_nciSource = source;
    if (m_nciSource != int(nci::Source::Geometry)) {
        // Leaving the geometric source: the contacts on screen no longer belong to
        // the newly selected source until a calculation delivers them.
        m_nciResult.contacts.clear();
        m_nciResult.summary.clear();
    }
    refreshNciOverlay();
    emit nciSourceChanged(m_nciSource);
}

void MoleculeViewer::setNciOptions(const nci::Options& options)
{
    m_nciOptions = options;
    refreshNciOverlay();
    emit nciOptionsChanged(m_nciOptions);
}

void MoleculeViewer::setNciLabelsVisible(bool on)
{
    m_nciLabelsVisible = on;
    if (m_scene)
        m_scene->setNciLabelsVisible(on);
}

void MoleculeViewer::setNciResult(const nci::Result& result)
{
    m_nciResult = result;
    const bool changed = (m_nciSource != int(result.source));
    m_nciSource = int(result.source);
    pushNciToScene();
    emit nciResultChanged(m_nciResult);
    if (changed)
        emit nciSourceChanged(m_nciSource);
}

// Claude Generated 2026 - Wavefunction isosurfaces (MainWindow::requestSurfaces).
void MoleculeViewer::setIsosurfaces(const QByteArray& verticesA, const QByteArray& indicesA,
    const QVector3D& minA, const QVector3D& maxA, const QByteArray& verticesB,
    const QByteArray& indicesB, const QVector3D& minB, const QVector3D& maxB)
{
    if (m_scene)
        m_scene->setSurfaces(verticesA, indicesA, minA, maxA, verticesB, indicesB, minB, maxB);
}

void MoleculeViewer::clearIsosurfaces()
{
    if (m_scene)
        m_scene->clearSurfaces();
}

void MoleculeViewer::setIsosurfacesShown(bool on)
{
    if (m_scene)
        m_scene->setSurfaceShown(on);
}

void MoleculeViewer::setIsosurfaceStyle(const QColor& a, const QColor& b, float opacity)
{
    if (m_scene)
        m_scene->setSurfaceStyle(a, b, opacity);
}

void MoleculeViewer::setHeldMarkers(const QVector<int>& atoms, const QVector<QPair<int, int>>& bonds)
{
    if (m_scene)
        m_scene->setHeld(atoms, bonds);
}

void MoleculeViewer::setAtomCharges(const QVector<float>& charges)
{
    if (m_currentFrame < 0 || m_currentFrame >= m_trajectoryAtoms.size())
        return;
    QVector<Atom>& atoms = m_trajectoryAtoms[m_currentFrame];
    if (charges.size() != atoms.size())
        return;
    for (int i = 0; i < atoms.size(); ++i)
        atoms[i].charge = charges[i];
    // Full rebuild: the "By Charge" scheme colours atoms AND bonds from this.
    syncSceneToController(m_currentFrame, /*resetCamera=*/false, /*fullRebuild=*/true,
        /*keepView=*/true);
}

// ---- Fragment tinting for host-guest systems (Claude Generated 2026) ----
//
// Fragments are the connected components of the bond graph; the scene controller
// owns them because it owns the structure. The largest fragment stays in its plain
// scheme colour and the others are shifted, which is what makes a guest read as a
// guest inside a host.

QVector<QPair<QString, int>> MoleculeViewer::getFragments() const
{
    QVector<QPair<QString, int>> out;
    if (!m_scene)
        return out;
    for (const SceneController::FragmentInfo& f : m_scene->fragments())
        out.append({ f.formula, f.atomCount });
    return out;
}

void MoleculeViewer::setFragmentTint(bool on, float strength)
{
    m_fragmentTint = on;
    m_fragmentTintStrength = strength;
    if (m_scene)
        m_scene->setFragmentTint(on, strength);
}

QColor MoleculeViewer::getFragmentColor(int fragment) const
{
    return m_scene ? m_scene->fragmentColor(fragment) : QColor();
}

void MoleculeViewer::setFragmentColor(int fragment, const QColor& color)
{
    if (m_scene)
        m_scene->setFragmentColorOverride(fragment, color);
}

bool MoleculeViewer::hasFragmentColorOverride(int fragment) const
{
    return m_scene && m_scene->hasFragmentColorOverride(fragment);
}

void MoleculeViewer::setFragmentScale(float scale)
{
    m_fragmentScale = scale;
    if (m_scene)
        m_scene->setFragmentScale(scale);
}

float MoleculeViewer::getFragmentScaleFor(int fragment) const
{
    return m_scene ? m_scene->fragmentScaleFor(fragment) : 1.0f;
}

void MoleculeViewer::setFragmentScaleOverride(int fragment, float scale)
{
    if (m_scene)
        m_scene->setFragmentScaleOverride(fragment, scale);
}

float MoleculeViewer::getFragmentTintStrengthFor(int fragment) const
{
    return m_scene ? m_scene->fragmentTintStrengthFor(fragment) : 0.0f;
}

void MoleculeViewer::setFragmentTintStrengthOverride(int fragment, float strength)
{
    if (m_scene)
        m_scene->setFragmentTintStrengthOverride(fragment, strength);
}

void MoleculeViewer::resetFragmentOverrides()
{
    if (m_scene)
        m_scene->clearFragmentOverrides();
}

void MoleculeViewer::setNciKindColor(int paletteKey, const QColor& color)
{
    if (color.isValid())
        m_nciPalette.insert(paletteKey, color);
    else
        m_nciPalette.remove(paletteKey);
    pushNciToScene();
    emit nciPaletteChanged();
}

QColor MoleculeViewer::getNciKindColor(int paletteKey) const
{
    const auto it = m_nciPalette.constFind(paletteKey);
    if (it != m_nciPalette.constEnd() && it.value().isValid())
        return it.value();
    // Default colour of that key: the repulsive electrostatic key needs a positive
    // energy to select the repulsive half of the default palette.
    if (paletteKey == nci::ElectrostaticRepulsiveKey)
        return nci::kindColor(nci::Kind::Electrostatic, 1.0);
    return nci::kindColor(static_cast<nci::Kind>(paletteKey), -1.0);
}

void MoleculeViewer::resetNciKindColors()
{
    if (m_nciPalette.isEmpty())
        return;
    m_nciPalette.clear();
    pushNciToScene();
    emit nciPaletteChanged();
}

void MoleculeViewer::setNciPalette(const nci::Palette& palette)
{
    if (m_nciPalette == palette)
        return;
    m_nciPalette = palette;
    pushNciToScene();
    emit nciPaletteChanged();
}

// ---- Coarse-grained bead types (Claude Generated 2026) ----
//
// VTF beads carry a type label instead of an element, and the "By Type" scheme
// derives a stable colour from it. These forward to the scene controller, which
// owns the structure and therefore knows which types are actually present.

QVector<QPair<QString, int>> MoleculeViewer::getBeadTypes() const
{
    return m_scene ? m_scene->beadTypes() : QVector<QPair<QString, int>>();
}

QColor MoleculeViewer::getBeadTypeColor(const QString& type) const
{
    return m_scene ? m_scene->typeColor(type) : QColor();
}

void MoleculeViewer::setBeadTypeColor(const QString& type, const QColor& color)
{
    if (m_scene)
        m_scene->setTypeColorOverride(type, color);
}

void MoleculeViewer::resetBeadTypeColors()
{
    if (m_scene)
        m_scene->clearTypeColorOverrides();
}

QHash<QString, QColor> MoleculeViewer::getBeadTypeColors() const
{
    return m_scene ? m_scene->typeColorOverrides() : QHash<QString, QColor>();
}

void MoleculeViewer::setBeadTypeColors(const QHash<QString, QColor>& colors)
{
    if (m_scene)
        m_scene->setTypeColorOverrides(colors);
}

void MoleculeViewer::refreshNciOverlay()
{
    if (!m_scene)
        return;
    if (m_nciSource == 0) {
        m_scene->setNciVisible(false);
        return;
    }
    if (m_currentFrame < 0 || m_currentFrame >= m_trajectoryAtoms.size()) {
        m_scene->setNciVisible(false);
        return;
    }

    const QVector<Atom>& atoms = m_trajectoryAtoms[m_currentFrame];
    if (atoms.size() > kNciAtomLimit) {
        m_scene->setNciVisible(false);
        return;
    }

    if (m_nciSource == int(nci::Source::Geometry)) {
        const QVector<Bond> bonds = m_currentFrame < m_trajectoryBonds.size()
            ? m_trajectoryBonds[m_currentFrame]
            : QVector<Bond>();
        if (m_nciOptions.piStacking && !m_nciRingsValid) {
            m_nciRings = nci::findAromaticRings(atoms.size(), bonds);
            m_nciRingsValid = true;
        }
        m_nciResult.source = nci::Source::Geometry;
        m_nciResult.frame = m_currentFrame;
        m_nciResult.contacts = nci::detectGeometric(atoms, bonds, m_nciOptions, &m_nciRings);
        m_nciResult.summary = nci::summarize(m_nciResult.contacts, nci::Source::Geometry);
        if (m_nciResult.contacts.size() >= m_nciOptions.maxContacts)
            m_nciResult.summary += tr(" (list capped at %1)").arg(m_nciOptions.maxContacts);
    } else {
        // Calculated source: keep the pairs, refresh their geometry for this frame.
        nci::refreshGeometry(m_nciResult.contacts, atoms, m_nciOptions);
    }
    if (m_nciLiveContacts) {
        // Live GFN-FF frame: the force field ships its full candidate enumeration,
        // so gate it down to the terms engaged in this frame before drawing.
        nci::applyGeometricGate(m_nciResult.contacts, atoms, m_nciOptions);
        const int dropped = nci::rankAndTruncate(m_nciResult.contacts, m_nciOptions);
        m_nciResult.summary = nci::summarize(m_nciResult.contacts, m_nciResult.source)
            + nci::truncationNote(dropped);
        m_nciLiveContacts = false;
    }

    pushNciToScene();
    emit nciResultChanged(m_nciResult);
}

void MoleculeViewer::pushNciToScene()
{
    if (!m_scene)
        return;
    if (m_currentFrame < 0 || m_currentFrame >= m_trajectoryAtoms.size()) {
        m_scene->setNciVisible(false);
        return;
    }
    const QVector<Atom>& atoms = m_trajectoryAtoms[m_currentFrame];

    const auto centroid = [&atoms](const QVector<int>& ring) {
        QVector3D c;
        int used = 0;
        for (int idx : ring) {
            if (idx >= 0 && idx < atoms.size()) {
                c += atoms[idx].position;
                ++used;
            }
        }
        return used > 0 ? c / float(used) : QVector3D();
    };

    QVector<SceneController::NciSegment> segs;
    segs.reserve(m_nciResult.contacts.size());
    for (const nci::Contact& c : m_nciResult.contacts) {
        SceneController::NciSegment seg;
        if (c.kind == nci::Kind::PiStacking) {
            if (c.ringA.isEmpty() || c.ringB.isEmpty())
                continue;
            seg.a = centroid(c.ringA);
            seg.b = centroid(c.ringB);   // centroids: nothing to trim against
            seg.ownerA = c.ringA.first();  // the rings' molecules, for hidden kinds
            seg.ownerB = c.ringB.first();
        } else {
            const int from = c.bridge >= 0 ? c.bridge : c.donor;
            if (from < 0 || from >= atoms.size() || c.acceptor < 0 || c.acceptor >= atoms.size())
                continue;
            seg.a = atoms[from].position;
            seg.b = atoms[c.acceptor].position;
            seg.atomA = from;
            seg.atomB = c.acceptor;
        }

        // Strength is encoded twice - line thickness and alpha - so a weak contact
        // reads as a faint thin line without needing a legend.
        QColor colour = nci::kindColor(c.kind, c.energy, m_nciPalette);
        colour.setAlpha(qBound(60, int(120.0f + 135.0f * c.score), 255));
        seg.color = colour;
        seg.radius = 0.03f + 0.05f * qBound(0.0f, c.score, 1.0f);

        if (c.hasEnergy)
            seg.label = QStringLiteral("%1 kJ/mol").arg(c.energy, 0, 'f', 1);
        else
            seg.label = QStringLiteral("%1 \u00C5").arg(c.distance, 0, 'f', 2);
        segs.append(seg);
    }

    m_scene->setNciLabelsVisible(m_nciLabelsVisible);
    m_scene->setNciContacts(segs);
    m_scene->setNciVisible(!segs.isEmpty());
}

void MoleculeViewer::applyWallVisibility()
{
    if (!m_scene)
        return;
    if (!m_wallEnabled || !m_wallVisibleOverride) {
        m_scene->setWallVisible(false);
        return;
    }
    if (m_wallType == 2) {
        // Rectangular: needs explicit, ordered bounds to draw a real cuboid.
        const bool valid = m_wallMax.x() > m_wallMin.x()
            && m_wallMax.y() > m_wallMin.y()
            && m_wallMax.z() > m_wallMin.z();
        if (valid)
            m_scene->setWallBox(m_wallMin, m_wallMax);
        else
            m_scene->setWallVisible(false);
    } else if (m_wallType == 1) {
        if (m_wallRadius > 0.0f)
            m_scene->setWallSphere(m_wallRadius);
        else
            m_scene->setWallVisible(false);
    } else {
        m_scene->setWallVisible(false);
    }
    computeWallViolations();  // recolour box + emit count for the current frame
}

// Claude Generated 2026 - Count atoms of the current frame outside the
// configured wall region (rect: any axis outside [min,max]; spheric: |r| >
// radius), recolour the wireframe red on violations, and emit the count so the
// Simulation widget can show a live "N atoms outside" status. No-op when walls
// are disabled/hidden or no molecule is loaded.
void MoleculeViewer::computeWallViolations()
{
    if (!m_wallEnabled || !m_wallVisibleOverride || !m_scene) {
        if (m_wallViolationCount != 0) {
            m_wallViolationCount = 0;
            emit wallViolationChanged(0);
        }
        return;
    }
    const int frame = (m_currentFrame >= 0 && m_currentFrame < m_trajectoryAtoms.size())
        ? m_currentFrame : (m_trajectoryAtoms.isEmpty() ? -1 : 0);
    if (frame < 0) {
        if (m_wallViolationCount != 0) {
            m_wallViolationCount = 0;
            emit wallViolationChanged(0);
            m_scene->setWallColor(QColor(200, 200, 205));
        }
        return;
    }
    const QVector<Atom>& atoms = m_trajectoryAtoms[frame];
    int count = 0;
    if (m_wallType == 2) {
        for (const auto& a : atoms) {
            const QVector3D& p = a.position;
            if (p.x() < m_wallMin.x() || p.x() > m_wallMax.x()
                || p.y() < m_wallMin.y() || p.y() > m_wallMax.y()
                || p.z() < m_wallMin.z() || p.z() > m_wallMax.z())
                ++count;
        }
    } else if (m_wallType == 1) {
        for (const auto& a : atoms) {
            if (a.position.length() > m_wallRadius)
                ++count;
        }
    }
    if (count != m_wallViolationCount) {
        m_wallViolationCount = count;
        emit wallViolationChanged(count);
#ifdef DEBUG_ON
        qDebug() << "Wall violations:" << count;
#endif
    }
    // Red when any atom is outside, grey when all inside.
    m_scene->setWallColor(count > 0 ? QColor(230, 70, 70) : QColor(200, 200, 205));
}

void MoleculeViewer::buildForceAdjacency()
{
    if (m_trajectoryAtoms.isEmpty() || m_trajectoryBonds.isEmpty()) {
        m_forceAdjacency.clear();
        return;
    }
    m_forceAdjacency = forceinjector::buildAdjacency(
        m_trajectoryAtoms[0].size(), m_trajectoryBonds[0]);
}

void MoleculeViewer::updateForceVectors()
{
    if (!m_scene)
        return;
    if (!m_forceVectorsVisible || m_grabbedAtom < 0 || m_trajectoryAtoms.isEmpty()) {
        m_scene->setForceArrows({});
        return;
    }
    const int frame = (m_currentFrame >= 0 && m_currentFrame < m_trajectoryAtoms.size()) ? m_currentFrame : 0;
    const QVector<Atom>& atoms = m_trajectoryAtoms[frame];
    if (m_grabbedAtom >= atoms.size()) {
        m_scene->setForceArrows({});
        return;
    }

    // Non-negated force = the direction the atom actually moves (toward the cursor).
    const QVector3D modelForce = computeGrabForce(m_lastMousePos, m_grabbedAtom);
    if (modelForce.lengthSquared() < 1e-10f) {
        m_scene->setForceArrows({});
        return;
    }

    QVector<SceneController::Arrow> arrows;
    const float kScale = 8.0f;
    const float kMin = 0.6f;
    const float kMax = qMax(3.0f, m_scene->sceneExtent());

    // Claude Generated 2026 - Arrows are model-local (drawn under moleculeRoot): they turn with
    // the molecule, and the headset, which has its own rotation, can show the same table.
    auto pushArrow = [&](int i, const QVector3D& modelF, bool seed) {
        if (modelF.lengthSquared() < 1e-12f)
            return;
        SceneController::Arrow a;
        a.origin = atoms[i].position;
        a.dir = modelF.normalized();
        a.length = qBound(kMin, modelF.length() * kScale, kMax);
        a.color = seed ? QColor(255, 230, 60) : QColor(255, 140, 0);
        arrows.append(a);
    };

    // Mirror exactly what the integrator applies: the same shell distribution.
    if (!m_forceAdjacency.isEmpty()) {
        Eigen::Vector3d f(modelForce.x(), modelForce.y(), modelForce.z());
        Eigen::MatrixXd dist = forceinjector::distributeForce(
            m_grabbedAtom, f, m_forceAdjacency, m_grabAlpha, m_grabMaxShells, atoms.size());
        for (int i = 0; i < atoms.size(); ++i) {
            Eigen::Vector3d row = dist.row(i);
            if (row.squaredNorm() > 1e-14)
                pushArrow(i, QVector3D(float(row.x()), float(row.y()), float(row.z())), i == m_grabbedAtom);
        }
    } else {
        pushArrow(m_grabbedAtom, modelForce, true);
    }
    m_scene->setForceArrows(arrows);
}

// ---------------------------------------------------------------------------
// Measurement overlay (M2): distance (2), angle (3), dihedral (4)
// ---------------------------------------------------------------------------
void MoleculeViewer::updateMeasurement(int frameIndex)
{
    if (!m_scene)
        return;
    const int wanted = (frameIndex >= 0) ? frameIndex : m_currentFrame;
    const int frame = (wanted >= 0 && wanted < m_trajectoryAtoms.size()) ? wanted : -1;
    if (m_measurementMode == 0 || frame < 0) {
        m_scene->setMeasurement({}, QString());
        return;
    }
    const QVector<Atom>& atoms = m_trajectoryAtoms[frame];

    // Auto-detect the measurement TYPE from how many atoms are picked:
    // 2 = distance, 3 = angle, 4 = dihedral. Capped at 4; a 5th new pick restarts.
    QVector<int> idx;
    for (int a : m_selectedAtoms)
        if (a >= 0 && a < atoms.size())
            idx.append(a);
    if (idx.size() > 4)
        idx = idx.mid(idx.size() - 4, 4);

    // Lines between consecutive picks (drawn even while incomplete). Model-local, like the
    // atoms: they turn with the molecule and the headset shows the same table.
    QVector<QPair<QVector3D, QVector3D>> lines;
    for (int i = 0; i + 1 < idx.size(); ++i)
        lines.append({ atoms[idx[i]].position, atoms[idx[i + 1]].position });

    QStringList names;
    for (int a : idx)
        names << QStringLiteral("%1%2").arg(atoms[a].element).arg(a);
    const int n = idx.size();

    QString text;
    if (n == 0) {
        text = tr("Measure — click atoms: 2 = distance, 3 = angle, 4 = dihedral");
    } else if (n == 1) {
        text = tr("Measure: %1 — pick another atom (click an atom again to deselect)").arg(names[0]);
    } else {
        // Show ALL geometric quantities for the picked set, not just the single
        // "auto-detected" one: every pairwise distance, the chain angles, and the
        // dihedral(s). Claude Generated.
        // Same functions the live charts use (src/measurements.h), so a number in
        // this HUD and the same number in a plot cannot drift apart.
        auto pos = [&](int k) { return atoms[idx[k]].position; };
        QStringList parts;

        QStringList dists;
        for (int i = 0; i < n; ++i)
            for (int j = i + 1; j < n; ++j)
                dists << QStringLiteral("%1–%2 %3").arg(names[i], names[j])
                             .arg(measure::distance(pos(i), pos(j)), 0, 'f', 3);
        parts << tr("d[Å]:  ") + dists.join(QStringLiteral("   "));

        if (n >= 3) {
            QStringList angs;
            for (int i = 0; i + 2 < n; ++i)
                angs << QStringLiteral("%1-%2-%3 %4°").arg(names[i], names[i + 1], names[i + 2])
                            .arg(measure::angleDeg(pos(i), pos(i + 1), pos(i + 2)), 0, 'f', 1);
            parts << tr("∠[°]:  ") + angs.join(QStringLiteral("   "));
        }
        if (n >= 4) {
            QStringList dihs;
            for (int i = 0; i + 3 < n; ++i) {
                const double dih = measure::dihedralDeg(pos(i), pos(i + 1), pos(i + 2), pos(i + 3));
                dihs << QStringLiteral("%1-%2-%3-%4 %5°")
                            .arg(names[i], names[i + 1], names[i + 2], names[i + 3]).arg(dih, 0, 'f', 1);
            }
            parts << tr("φ[°]:  ") + dihs.join(QStringLiteral("   "));
        }
        text = parts.join(QStringLiteral("\n"));
    }
    m_scene->setMeasurement(lines, text);
}

// ---------------------------------------------------------------------------
// Bond editing via an atom pair (M2)
// ---------------------------------------------------------------------------
void MoleculeViewer::performBondEdit(int a, int b)
{
    if (a == b || m_currentFrame < 0 || m_currentFrame >= m_trajectoryBonds.size())
        return;
    QVector<Bond>& bonds = m_trajectoryBonds[m_currentFrame];
    int found = -1;
    for (int i = 0; i < bonds.size(); ++i)
        if ((bonds[i].atom1 == a && bonds[i].atom2 == b) || (bonds[i].atom1 == b && bonds[i].atom2 == a)) {
            found = i;
            break;
        }
    // Claude Generated 2026 - Determine the actual change first so a no-op click
    // (add on existing bond, delete on missing one) neither snapshots nor rebuilds.
    switch (m_bondEditMode) {
    case 1: // add
        if (found >= 0)
            return;
        emit editSnapshotRequested(tr("Before bond edit"));  // pre-edit state for undo
        bonds.append({ a, b, 1 });
        break;
    case 2: // delete
        if (found < 0)
            return;
        emit editSnapshotRequested(tr("Before bond edit"));
        bonds.remove(found);
        break;
    case 3: // cycle order 1->2->3->1
        if (found < 0)
            return;
        emit editSnapshotRequested(tr("Before bond edit"));
        bonds[found].bondOrder = (bonds[found].bondOrder % 3) + 1;
        break;
    default:
        return;
    }
    // Connectivity changed: same follow-up canon as finalizeEdit() so the NCI
    // overlay, fragment tinting, clash feedback and the atom table stay current.
    refreshVisualization(); // rebuild geometry, keep the camera
    buildForceAdjacency();
    invalidateNciTopology();
    emit fragmentsChanged();
    refreshNciOverlay();
    computeCollisions();
    onStructureChanged();   // trigger XYZ auto-save (if a file is loaded)
    emit moleculeUpdated(m_trajectoryAtoms[m_currentFrame], getCurrentFrameBonds());
}

// ---------------------------------------------------------------------------
// Scene population
// ---------------------------------------------------------------------------
void MoleculeViewer::syncSceneToController(int frameIndex, bool resetCamera, bool fullRebuild,
    bool keepView)
{
    if (!m_scene || frameIndex < 0 || frameIndex >= m_trajectoryAtoms.size())
        return;
    const QVector<Atom>& atoms = m_trajectoryAtoms[frameIndex];

    if (fullRebuild) {
        QVector<SceneController::AtomDatum> sa;
        sa.reserve(atoms.size());
        for (const Atom& a : atoms)
            sa.append({ a.position, a.element, a.charge, a.radius, a.type });
        QVector<SceneController::BondDatum> sb;
        if (frameIndex < m_trajectoryBonds.size()) {
            const QVector<Bond>& bonds = m_trajectoryBonds[frameIndex];
            sb.reserve(bonds.size());
            for (const Bond& b : bonds)
                sb.append({ b.atom1, b.atom2, b.bondOrder });
        }
        m_scene->setStructure(sa, sb, keepView); // keepView: no bounds/camera change
        m_scene->setSelection(m_selectedAtoms);
        if (keepView) {
            // structure editing: keep the user's exact orientation/zoom/pan.
        } else if (!resetCamera) {
            // Keep the user's current orientation/zoom across a refresh.
            m_scene->setRootRotation(m_modelRotation);
        } else {
            m_modelRotation = QQuaternion();
        }
    } else {
        QVector<QVector3D> pos;
        pos.reserve(atoms.size());
        for (const Atom& a : atoms)
            pos.append(a.position);
        m_scene->updatePositions(pos);
    }

    // A full rebuild means the atom or bond set itself changed (load, edit, paste,
    // delete), so ring perception has to run again - and the set of bead types may
    // have changed with it.
    if (fullRebuild) {
        invalidateNciTopology();
        emit beadTypesChanged();
        emit fragmentsChanged();
    }

    // The NCI overlay follows every geometry change through this one funnel
    // (frame change, live MD/Opt step, structure edit, refresh). Cheap no-op when
    // the overlay is off, which is the default.
    refreshNciOverlay();
    updateVrStatus();
}

void MoleculeViewer::clearScene()
{
    if (m_scene)
        m_scene->clear();
    m_modelRotation = QQuaternion();
}

void MoleculeViewer::clearScenePublic()
{
    clearScene();
}

void MoleculeViewer::addMolecule(const QVector<Atom>& atoms, const QVector<Bond>& bonds)
{
    if (atoms.isEmpty()) {
        qWarning() << "Empty atom list - cannot calculate molecule center";
        return;
    }

    QVector3D mn = atoms[0].position;
    QVector3D mx = atoms[0].position;
    for (const Atom& atom : atoms) {
        mn = QVector3D(qMin(mn.x(), atom.position.x()), qMin(mn.y(), atom.position.y()), qMin(mn.z(), atom.position.z()));
        mx = QVector3D(qMax(mx.x(), atom.position.x()), qMax(mx.y(), atom.position.y()), qMax(mx.z(), atom.position.z()));
    }
    m_moleculeCenter = (mn + mx) * 0.5f;
    m_moleculeRadius = (mx - mn).length() * 0.5f;
    if (m_moleculeRadius < 1.0f)
        m_moleculeRadius = 10.0f;

    const QVector<Bond> actualBonds = bonds.isEmpty() ? detectBonds(atoms) : bonds;

    m_trajectoryAtoms.clear();
    m_trajectoryBonds.clear();
    m_trajectoryAtoms.append(atoms);
    m_trajectoryBonds.append(actualBonds);
    m_frameCount = 1;
    m_currentFrame = 0;

    // Single structure: no frame nav / playback.
    if (m_frameControlWidget)
        m_frameControlWidget->setVisible(false);
    if (m_playbackWidget)
        m_playbackWidget->setVisible(false);

    if (m_bondEditor)
        m_bondEditor->setAtoms(atoms);
    if (m_perfOpt)
        m_perfOpt->setAtomCount(atoms.size());

    syncSceneToController(0, /*resetCamera=*/true, /*fullRebuild=*/true);
    buildForceAdjacency();

    m_moleculeDirty = false;
    emit moleculeUpdated(m_trajectoryAtoms[0], m_trajectoryBonds[0]);
}

// Claude Generated 2026 - Merge a molecule into the current scene (single-frame only):
// append atoms/bonds, select the new atoms, and start placement without a camera jump.
void MoleculeViewer::appendMolecule(const QVector<Atom>& newAtoms, const QVector<Bond>& newBonds,
    bool startPlacement, const QVector<QVector3D>& existingPositions, bool bondsComplete)
{
    if (newAtoms.isEmpty())
        return;
    if (m_trajectoryAtoms.isEmpty()) {
        // Nothing loaded yet, so this IS a load -- and it goes the way a load goes.
        // setTrajectoryData is the path every file load takes; addMolecule builds
        // the scene directly with a camera reset, which is a path the application
        // otherwise avoids on an empty scene (the builder deliberately seeds its
        // first atom around it). Filling a container into an empty scene was the
        // one caller that still went that way. Claude Generated 2026.
        const QVector<Bond> bonds = (newBonds.isEmpty() && !bondsComplete) ? detectBonds(newAtoms) : newBonds;
        setTrajectoryData({ newAtoms }, { bonds });
        return;
    }
    if (!canEditStructure()) {
        qWarning() << "appendMolecule: structure edits need a single frame and no running simulation";
        return;
    }
    emit editSnapshotRequested(tr("Before add molecule"));  // pre-merge state for undo
    QVector<Atom>& atoms = m_trajectoryAtoms[m_currentFrame];
    if (existingPositions.size() == atoms.size()) {
        for (int i = 0; i < atoms.size(); ++i)
            atoms[i].position = existingPositions[i];
    }
    const int base = atoms.size();
    atoms += newAtoms;

    const QVector<Bond> appended = (newBonds.isEmpty() && !bondsComplete) ? detectBonds(newAtoms) : newBonds;
    if (m_currentFrame >= m_trajectoryBonds.size())
        m_trajectoryBonds.resize(m_currentFrame + 1);
    for (const Bond& b : appended)
        m_trajectoryBonds[m_currentFrame].append({ b.atom1 + base, b.atom2 + base, b.bondOrder });

    if (m_bondEditor)
        m_bondEditor->setAtoms(atoms);
    if (m_perfOpt)
        m_perfOpt->setAtomCount(atoms.size());

    // Select the newly added atoms and rebuild without recentring the camera.
    QVector<int> added;
    for (int i = base; i < atoms.size(); ++i)
        added.append(i);
    m_selectedAtoms = added;
    syncSceneToController(m_currentFrame, /*resetCamera=*/false, /*fullRebuild=*/true, /*keepView=*/true);
    selectAtoms(added, /*append=*/false);
    buildForceAdjacency();
    if (startPlacement && !editMode())
        setEditMode(true);          // placement implies edit mode
    m_moveRefLocal = selectionCentroidLocal();
    computeCollisions();
    onStructureChanged();
    emit moleculeUpdated(m_trajectoryAtoms[m_currentFrame], getCurrentFrameBonds());
}

void MoleculeViewer::setOverlayWorkspace(const QVector<Atom>& refAtoms,
    const QVector<Bond>& refBonds, bool refVisible, const QColor& refTint,
    const QVector<OverlaySpec>& overlays, bool resetView)
{
    if (!m_scene)
        return;
    if (resetView) {
        if (refAtoms.isEmpty()) {
            clearOverlays();
            return;
        }
        // Reference changed: make it the primary structure (reframes the camera, and the
        // structure reset clears any existing overlays).
        addMolecule(refAtoms, refBonds);
    } else {
        // Only the overlay set changed: keep the current primary + camera.
        clearOverlays();
    }
    setPrimaryVisible(refVisible);
    setPrimaryTint(refTint);
    for (const OverlaySpec& o : overlays) {
        const int idx = addOverlay(o.atoms, o.tint, o.sizeScale);
        if (idx >= 0 && !o.visible)
            m_scene->setOverlayVisible(idx, false);
    }
}

int MoleculeViewer::addOverlay(const QVector<Atom>& targetAtoms, const QColor& tint,
    float sizeScale, const QVector<Bond>& targetBonds)
{
    if (targetAtoms.isEmpty() || !m_scene)
        return -1;

    const QVector<Bond> tBonds = targetBonds.isEmpty() ? detectBonds(targetAtoms) : targetBonds;
    QVector<SceneController::AtomDatum> ta;
    ta.reserve(targetAtoms.size());
    for (const Atom& a : targetAtoms)
        ta.append({ a.position, a.element, a.charge, a.radius, a.type });
    QVector<SceneController::BondDatum> tb;
    tb.reserve(tBonds.size());
    for (const Bond& b : tBonds)
        tb.append({ b.atom1, b.atom2, b.bondOrder });
    return m_scene->addOverlayStructure(ta, tb, tint, sizeScale);
}

void MoleculeViewer::setOverlayTint(int index, const QColor& tint)
{
    if (m_scene)
        m_scene->setOverlayTint(index, tint);
}

void MoleculeViewer::setOverlaySize(int index, float sizeScale)
{
    if (m_scene)
        m_scene->setOverlaySize(index, sizeScale);
}

void MoleculeViewer::setOverlayVisible(int index, bool visible)
{
    if (m_scene)
        m_scene->setOverlayVisible(index, visible);
}

void MoleculeViewer::setPrimaryVisible(bool visible)
{
    if (m_scene)
        m_scene->setPrimaryVisible(visible);
}

void MoleculeViewer::setPrimaryTint(const QColor& tint)
{
    if (m_scene)
        m_scene->setPrimaryTint(tint);
}

void MoleculeViewer::clearOverlays()
{
    if (m_scene)
        m_scene->clearOverlay();
}

int MoleculeViewer::overlayCount() const
{
    return m_scene ? m_scene->overlayCount() : 0;
}

void MoleculeViewer::setTrajectoryData(const QVector<QVector<Atom>>& atoms, const QVector<QVector<Bond>>& bonds)
{
    m_trajectoryAtoms = atoms;
    m_frameCount = atoms.size();
    m_currentFrame = 0;
    m_moleculeDirty = false;
    // Claude Generated 2026 - A new structure has its own molecule kinds.
    if (!m_hiddenMoleculeKinds.isEmpty()) {
        m_hiddenMoleculeKinds.clear();
        pushVisibilityToScene();
        emit hiddenMoleculeKindsChanged();
    }

    m_trajectoryBonds.clear();
    if (bonds.isEmpty() || (bonds.size() == atoms.size() && bonds[0].isEmpty())) {
        for (int i = 0; i < atoms.size(); ++i)
            m_trajectoryBonds.append(detectBonds(atoms[i]));
    } else {
        m_trajectoryBonds = bonds;
    }

    if (m_frameSlider && m_frameLabel && m_frameJumpBox && m_frameControlWidget) {
        m_frameSlider->setMaximum(m_frameCount - 1);
        m_frameJumpBox->blockSignals(true);  // a clamped value must not trigger a jump
        m_frameJumpBox->setMaximum(qMax(1, m_frameCount));
        m_frameJumpBox->blockSignals(false);
        m_frameLabel->setText(QString("1/%1").arg(m_frameCount));
        m_frameControlWidget->setVisible(m_frameCount > 1);
    }
    if (m_playbackWidget)
        m_playbackWidget->setVisible(m_frameCount > 1);

    if (m_frameCount > 0)
        showFrame(0);

    buildForceAdjacency();
    emit trajectoryLoaded(m_frameCount);
    if (m_frameCount > 0)
        emit moleculeUpdated(m_trajectoryAtoms[0], m_trajectoryBonds[0]);
}

void MoleculeViewer::showFrame(int frameIndex)
{
    if (frameIndex < 0 || frameIndex >= m_trajectoryAtoms.size())
        return;
    m_currentFrame = frameIndex;

    const QVector<Atom>& atoms = m_trajectoryAtoms[frameIndex];
    if (!atoms.isEmpty()) {
        QVector3D mn = atoms[0].position;
        QVector3D mx = atoms[0].position;
        for (const Atom& atom : atoms) {
            mn = QVector3D(qMin(mn.x(), atom.position.x()), qMin(mn.y(), atom.position.y()), qMin(mn.z(), atom.position.z()));
            mx = QVector3D(qMax(mx.x(), atom.position.x()), qMax(mx.y(), atom.position.y()), qMax(mx.z(), atom.position.z()));
        }
        m_moleculeCenter = (mn + mx) * 0.5f;
        m_moleculeRadius = (mx - mn).length() * 0.5f;
    }

    syncSceneToController(frameIndex, /*resetCamera=*/true, /*fullRebuild=*/true);

    if (m_frameSlider && m_frameLabel && m_frameJumpBox) {
        m_frameSlider->blockSignals(true);
        m_frameSlider->setValue(m_currentFrame);
        m_frameSlider->blockSignals(false);
        m_frameJumpBox->blockSignals(true);
        m_frameJumpBox->setValue(m_currentFrame + 1);
        m_frameJumpBox->blockSignals(false);
        m_frameLabel->setText(QString("%1/%2").arg(m_currentFrame + 1).arg(m_frameCount));
    }

    updateMeasurement(); // keep measurement lines/values on the new frame
    computeWallViolations();  // recolour box + status for the new frame
    emit frameChanged(m_currentFrame);
}

void MoleculeViewer::updateFramePositions(int frameIndex)
{
    if (frameIndex < 0 || frameIndex >= m_trajectoryAtoms.size())
        return;
    m_currentFrame = frameIndex;
    syncSceneToController(frameIndex, /*resetCamera=*/false, /*fullRebuild=*/false);

    if (m_frameSlider && m_frameLabel && m_frameJumpBox) {
        m_frameSlider->blockSignals(true);
        m_frameSlider->setValue(m_currentFrame);
        m_frameSlider->blockSignals(false);
        m_frameJumpBox->blockSignals(true);
        m_frameJumpBox->setValue(m_currentFrame + 1);
        m_frameJumpBox->blockSignals(false);
        m_frameLabel->setText(QString("%1/%2").arg(m_currentFrame + 1).arg(m_frameCount));
    }
    if (m_measurementMode != 0)
        updateMeasurement();  // Claude Generated 2026 - playback: lines and values follow the frame
    emit frameChanged(m_currentFrame);
}

void MoleculeViewer::nextFrame()
{
    if (m_currentFrame < m_trajectoryAtoms.size() - 1)
        showFrame(m_currentFrame + 1);
}

void MoleculeViewer::previousFrame()
{
    if (m_currentFrame > 0)
        showFrame(m_currentFrame - 1);
}

// Claude Generated 2026 - First/last jump for the playback bar + shortcuts.
void MoleculeViewer::firstFrame()
{
    if (m_trajectoryAtoms.size() > 0)
        showFrame(0);
}

void MoleculeViewer::lastFrame()
{
    if (m_trajectoryAtoms.size() > 0)
        showFrame(m_trajectoryAtoms.size() - 1);
}

namespace {
// Claude Generated 2026 - order-independent comparison of two bond sets (file-provided bonds may
// not be in ascending (i,j) order, so compare as a set rather than element-wise).
quint64 bondPairKey(int i, int j)
{
    return (static_cast<quint64>(qMin(i, j)) << 32) | static_cast<quint32>(qMax(i, j));
}
bool bondSetEqual(const QVector<MoleculeViewer::Bond>& a, const QVector<MoleculeViewer::Bond>& b)
{
    if (a.size() != b.size())
        return false;
    QSet<quint64> sa;
    sa.reserve(a.size());
    for (const MoleculeViewer::Bond& x : a)
        sa.insert(bondPairKey(x.atom1, x.atom2));
    for (const MoleculeViewer::Bond& x : b)
        if (!sa.contains(bondPairKey(x.atom1, x.atom2)))
            return false;
    return true;
}
}  // namespace

// Claude Generated 2026 - P3 frame coalescing (docs/WP-performance.md). See the
// declaration in view.h for why: this is the worker connection target now, not
// updateSimulationFrame directly.
void MoleculeViewer::onWorkerFrameReady(SimulationFramePtr frame)
{
    ++m_probeFramesIn;
    m_probeLastFrame.start();
    if (!m_probeBeat) {
        m_probeBeat = new QTimer(this);
        m_probeBeat->setTimerType(Qt::PreciseTimer);
        m_probeBeat->setInterval(10);
        connect(m_probeBeat, &QTimer::timeout, this, &MoleculeViewer::probeBeat);
    }
    if (!m_probeBeat->isActive()) {
        m_probeLast.start();
        m_probeWindow.start();
        m_probeUpdateNs = m_probeUpdateMaxNs = m_probeLateNs = m_probeLateMaxNs = 0;
        m_probeUpdates = m_probeBeats = 0;
        m_probeFramesIn = 1;
        m_probeBeat->start();
    }
    m_pendingFrame = frame;
    if (m_frameUpdateScheduled)
        return;  // a pass is already queued; it will pick up whatever is latest
    m_frameUpdateScheduled = true;
    QMetaObject::invokeMethod(this, [this]() {
        m_frameUpdateScheduled = false;
        SimulationFramePtr toProcess = m_pendingFrame;
        m_pendingFrame.reset();
        if (toProcess) {
            if (m_probePassClock.isValid())
                m_probeGapMaxMs = qMax(m_probeGapMaxMs, double(m_probePassClock.nsecsElapsed()) / 1e6);
            m_probePassClock.restart();
            QElapsedTimer pass;
            pass.start();
            updateSimulationFrame(toProcess);
            const qint64 ns = pass.nsecsElapsed();
            m_probeUpdateNs += ns;
            m_probeUpdateMaxNs = qMax(m_probeUpdateMaxNs, ns);
            ++m_probeUpdates;
        }
    }, Qt::QueuedConnection);
}

/// Claude Generated 2026 - 10 ms heartbeat of the GUI-thread probe: measures how late the event loop
/// runs it and, once per second, writes the `gui viewer` line to remote.log (see view.h).
void MoleculeViewer::probeBeat()
{
    const qint64 late = qMax<qint64>(0, m_probeLast.nsecsElapsed() - 10 * 1000 * 1000);
    m_probeLast.start();
    m_probeLateNs += late;
    m_probeLateMaxNs = qMax(m_probeLateMaxNs, late);
    ++m_probeBeats;
    if (m_probeWindow.elapsed() < 1000)
        return;
    const double s = m_probeWindow.restart() / 1000.0;
    const double passes = qMax(1, m_probeUpdates);
    const int atoms = m_trajectoryAtoms.isEmpty() ? 0 : int(m_trajectoryAtoms[0].size());
    remote::appendLog(QStringLiteral("gui viewer"),
        QStringLiteral("frames in %1/s, passes %2/s (rest coalesced), update %3 ms avg (max %4), "
                       "(bond detection %10 ms, scene sync %11 ms), event loop late %5 ms avg (max %6), longest gap between passes %9 ms, %7 atoms, dynamic bonds %8")
            .arg(m_probeFramesIn / s, 0, 'f', 1).arg(m_probeUpdates / s, 0, 'f', 1)
            .arg(m_probeUpdateNs / 1e6 / passes, 0, 'f', 2).arg(m_probeUpdateMaxNs / 1e6, 0, 'f', 1)
            .arg(m_probeLateNs / 1e6 / qMax(1, m_probeBeats), 0, 'f', 1).arg(m_probeLateMaxNs / 1e6, 0, 'f', 0)
            .arg(atoms).arg(m_dynamicBonds ? QStringLiteral("on") : QStringLiteral("off")).arg(m_probeGapMaxMs, 0, 'f', 0).arg(m_probeBondNs / 1e6 / passes, 0, 'f', 2).arg(m_probeSyncNs / 1e6 / passes, 0, 'f', 2));
    m_probeGapMaxMs = 0;
    m_probeBondNs = m_probeSyncNs = 0;
    m_probeFramesIn = m_probeUpdates = m_probeBeats = 0;
    m_probeUpdateNs = m_probeUpdateMaxNs = m_probeLateNs = m_probeLateMaxNs = 0;
    if (m_probeLastFrame.isValid() && m_probeLastFrame.elapsed() > 2000)
        m_probeBeat->stop();  // the run is over; the next frame restarts the probe
}

// Claude Generated 2026 - P0 GUI-side timing (docs/WP-performance.md). Wired from
// the same "Performance" checkbox the worker's own step-timing summary uses.
void MoleculeViewer::setPerformanceAnalysis(bool enabled, int interval)
{
    m_perfAnalysis = enabled;
    m_perfInterval = qMax(1, interval);
    m_perfFrameCount = 0;
    m_perfBondTotalUs = m_perfBondMaxUs = 0;
    m_perfRebuildTotalUs = m_perfRebuildMaxUs = 0;
    if (enabled)
        m_perfWindowTimer.start();
}

void MoleculeViewer::updateSimulationFrame(SimulationFramePtr frame)
{
    if (!frame)
        return;
    const auto& positions = frame->positions;
    const int n = static_cast<int>(positions.size());

    // Claude Generated 2026 - P0 timing; only started when enabled (checking the
    // flag costs less than an unconditional QElapsedTimer::start()).
    QElapsedTimer perfFrameClock;
    if (m_perfAnalysis)
        perfFrameClock.start();

    // Claude Generated 2026 - Live interaction overlay: while the GFN-FF source is
    // selected the contacts come from the running force field itself, so what is
    // drawn is what the simulation actually evaluates. Distances, angles and scores
    // are re-fitted against this frame further down (refreshNciOverlay).
    if (m_nciSource == int(nci::Source::GfnffParameters) && !frame->nciContacts.isEmpty()) {
        m_nciResult.source = nci::Source::GfnffParameters;
        m_nciResult.contacts = frame->nciContacts;
        m_nciLiveContacts = true;   // needs the geometric gate in refreshNciOverlay()
    }

    // Topology change -> rebuild (carry element/charge where possible).
    if (m_trajectoryAtoms.isEmpty() || m_trajectoryAtoms[0].size() != n) {
        QVector<Atom> atoms;
        atoms.reserve(n);
        const bool haveCache = !m_trajectoryAtoms.isEmpty();
        for (int i = 0; i < n; ++i) {
            Atom a;
            a.position = positions[i];
            if (haveCache && i < m_trajectoryAtoms[0].size()) {
                a.element = m_trajectoryAtoms[0][i].element;
                a.charge = m_trajectoryAtoms[0][i].charge;
            } else {
                a.element = QStringLiteral("C");
            }
            atoms.append(a);
        }
        addMolecule(atoms, {});
        return;
    }

    // In-place position update (keep element/charge).
    auto& refAtoms = m_trajectoryAtoms[0];
    for (int i = 0; i < n; ++i)
        refAtoms[i].position = positions[i];

    // Dynamic bonds: re-detect the bond graph from the new geometry so bond breaking/formation in
    // MD/Opt reactions is reflected by the drawn bonds. Only the (rare) topology-change frames
    // rebuild the bond instancing; stable frames stay on the fast position-only path. The bonds-only
    // rebuild keeps the camera/bounds fixed so a reaction event does not jolt the view.
    // Claude Generated 2026.
    bool topologyChanged = false;
    qint64 bondDetectUs = 0;  // Claude Generated 2026 - P0 timing
    QElapsedTimer probeStage;  // GUI-thread probe (probeBeat): bonds, then scene sync
    probeStage.start();
    if (!frame->bonds.empty()) {
        // Reactive GFN-FF: the force field's own bond list is the topology being
        // integrated, so it is drawn as-is (with its bond orders) and takes precedence
        // over the geometric re-detection below. The version counter changes only at
        // rebuild events, so quiet frames skip the copy. Claude Generated 2026.
        if (frame->topologyVersion != m_ffTopologyVersion && !m_trajectoryBonds.isEmpty()) {
            QVector<Bond> newBonds;
            newBonds.reserve(static_cast<int>(frame->bonds.size()));
            for (const FrameBond& b : frame->bonds) {
                if (b.a >= 0 && b.b >= 0 && b.a < n && b.b < n)
                    newBonds.append({ b.a, b.b, b.order });
            }
            m_trajectoryBonds[0] = newBonds;
            m_ffTopologyVersion = frame->topologyVersion;
            topologyChanged = true;
            invalidateNciTopology();  // rings may have opened/closed
            emit fragmentsChanged();  // a broken bond can split a fragment
        }
    } else if (m_dynamicBonds && !m_trajectoryBonds.isEmpty()) {
        QElapsedTimer bondClock;
        if (m_perfAnalysis)
            bondClock.start();
        QVector<Bond> newBonds = detectBondsHysteresis(refAtoms, m_trajectoryBonds[0]);
        if (m_perfAnalysis)
            bondDetectUs = bondClock.nsecsElapsed() / 1000;
        if (!bondSetEqual(newBonds, m_trajectoryBonds[0])) {
            m_trajectoryBonds[0] = newBonds;
            topologyChanged = true;
            invalidateNciTopology();  // rings may have opened/closed
            emit fragmentsChanged();  // a broken bond can split a fragment
        }
    }

    m_probeBondNs += probeStage.nsecsElapsed();
    probeStage.restart();
    syncSceneToController(0, /*resetCamera=*/false, /*fullRebuild=*/false);
    if (topologyChanged && m_scene) {
        QVector<SceneController::BondDatum> sb;
        sb.reserve(m_trajectoryBonds[0].size());
        for (const Bond& b : m_trajectoryBonds[0])
            sb.append({ b.atom1, b.atom2, b.bondOrder });
        m_scene->updateBonds(sb);
    }
    m_probeSyncNs += probeStage.nsecsElapsed();
    computeWallViolations();  // live MD: recolour box + status as atoms cross walls
    // Claude Generated 2026 - Measurement lines and HUD values follow the running
    // geometry (the live frame is written into frame 0, see refAtoms above).
    if (m_measurementMode != 0)
        updateMeasurement(0);

    // Reaction events (reactive GFN-FF): flash the atoms of every formed/broken bond
    // for half a second; a new event restarts the timer. Claude Generated 2026.
    if (!frame->events.isEmpty() && m_scene) {
        QVector<int> flash;
        for (const ReactEventView& ev : frame->events) {
            for (const auto& p : ev.formed) { flash.append(p.first); flash.append(p.second); }
            for (const auto& p : ev.broken) { flash.append(p.first); flash.append(p.second); }
        }
        if (!m_reactFlashTimer) {
            m_reactFlashTimer = new QTimer(this);
            m_reactFlashTimer->setSingleShot(true);
            m_reactFlashTimer->setInterval(500);
            connect(m_reactFlashTimer, &QTimer::timeout, this, [this]() {
                if (m_scene)
                    m_scene->setFlashAtoms({});
            });
        }
        m_scene->setFlashAtoms(flash);
        m_reactFlashTimer->start();
    }

    // Throttled cache notify (once per worker run).
    if (!m_moleculeDirty) {
        m_moleculeDirty = true;
        emit moleculeUpdated(m_trajectoryAtoms[0], m_trajectoryBonds[0]);
    }

    // Re-send the grab force at sim cadence while a grab is active.
    if (m_grabbedAtom >= 0) {
        QVector3D modelLocalForce = computeGrabForce(m_lastMousePos, m_grabbedAtom);
        emit atomForceRequested(kMouseGrabSource, m_grabbedAtom, -modelLocalForce, m_grabAlpha, m_grabMaxShells);
        updateForceVectors();
    }

    // Claude Generated 2026 - P0 GUI-side timing summary (docs/WP-performance.md).
    // "rebuild" = everything else in this function: scene sync (positions, bond
    // instancing, NCI, walls) minus the bond-detection time already carved out
    // above. Same reporting cadence/style as SimulationWorker's own step-time
    // summary, so both can be read side by side in the console.
    if (m_perfAnalysis) {
        const qint64 totalUs = perfFrameClock.nsecsElapsed() / 1000;
        const qint64 rebuildUs = qMax<qint64>(0, totalUs - bondDetectUs);
        m_perfBondTotalUs += bondDetectUs;
        m_perfBondMaxUs = qMax(m_perfBondMaxUs, bondDetectUs);
        m_perfRebuildTotalUs += rebuildUs;
        m_perfRebuildMaxUs = qMax(m_perfRebuildMaxUs, rebuildUs);
        ++m_perfFrameCount;
        if (m_perfFrameCount >= m_perfInterval) {
            const qint64 avgBondUs = m_perfBondTotalUs / m_perfFrameCount;
            const qint64 avgRebuildUs = m_perfRebuildTotalUs / m_perfFrameCount;
            const double guiFps = 1000.0 * m_perfFrameCount
                / std::max<qint64>(1, m_perfWindowTimer.elapsed());
            qDebug() << "=== GUI Performance [last" << m_perfFrameCount << "frames] ==="
                     << "atoms:" << n
                     << "bonds_avg:" << avgBondUs << "us max:" << m_perfBondMaxUs << "us"
                     << "rebuild_avg:" << avgRebuildUs << "us max:" << m_perfRebuildMaxUs << "us"
                     << "gui_fps:" << guiFps;
            m_perfFrameCount = 0;
            m_perfBondTotalUs = m_perfBondMaxUs = 0;
            m_perfRebuildTotalUs = m_perfRebuildMaxUs = 0;
            m_perfWindowTimer.restart();
        }
    }
}

// ---------------------------------------------------------------------------
// Camera / view commands
// ---------------------------------------------------------------------------
void MoleculeViewer::setDefaultView()
{
    m_modelRotation = QQuaternion();
    if (m_scene) {
        m_scene->setRootRotation(m_modelRotation);
        m_scene->resetView();
    }
}

void MoleculeViewer::resetView() { setDefaultView(); }

void MoleculeViewer::resetViewToMolecule() { setDefaultView(); }

// Claude Generated 2026 - Translate every trajectory frame so that the mass-weighted
// centre-of-mass coincides with the coordinate origin. Uses curcuma Elements tables
// for consistent masses. After shifting, the current frame is reloaded with a camera reset.
void MoleculeViewer::centerAtOrigin()
{
    if (m_trajectoryAtoms.isEmpty()) return;
    emit editSnapshotRequested(tr("Before center at origin"));  // Claude Generated 2026
    for (QVector<Atom>& frame : m_trajectoryAtoms) {
        if (frame.isEmpty()) continue;
        double totalMass = 0.0;
        QVector3D com;
        for (const Atom& a : frame) {
            const int z = Elements::String2Element(a.element.toLower().toStdString());
            const double mass = (z > 0 && z < static_cast<int>(Elements::AtomicMass.size()))
                ? Elements::AtomicMass[z] : 12.011;
            com += a.position * static_cast<float>(mass);
            totalMass += mass;
        }
        if (totalMass > 0.0) com /= static_cast<float>(totalMass);
        for (Atom& a : frame) a.position -= com;
    }
    showFrame(m_currentFrame);
}

void MoleculeViewer::getSelectedBounds(QVector3D& center, float& radius)
{
    if (m_trajectoryAtoms.isEmpty() || m_currentFrame >= m_trajectoryAtoms.size()) {
        center = m_moleculeCenter;
        radius = m_moleculeRadius;
        return;
    }
    const auto& atoms = m_trajectoryAtoms[m_currentFrame];
    if (atoms.isEmpty() || m_selectedAtoms.isEmpty()) {
        center = m_moleculeCenter;
        radius = m_moleculeRadius;
        return;
    }
    QVector3D sum(0, 0, 0);
    for (int idx : m_selectedAtoms)
        if (idx >= 0 && idx < atoms.size())
            sum += atoms[idx].position;
    center = sum / m_selectedAtoms.size();
    radius = 0.0f;
    for (int idx : m_selectedAtoms)
        if (idx >= 0 && idx < atoms.size())
            radius = qMax(radius, (atoms[idx].position - center).length());
    radius += 2.0f;
}

void MoleculeViewer::centerOnAtom(int atomIndex)
{
    if (!m_scene || m_trajectoryAtoms.isEmpty() || m_currentFrame >= m_trajectoryAtoms.size())
        return;
    const auto& atoms = m_trajectoryAtoms[m_currentFrame];
    if (atomIndex < 0 || atomIndex >= atoms.size())
        return;
    m_scene->fitToBounds(modelToWorld(atoms[atomIndex].position), 3.0f);
}

void MoleculeViewer::zoomToSelection(const QVector<int>& atomIndices)
{
    if (atomIndices.isEmpty()) {
        fitAllInView();
        return;
    }
    m_selectedAtoms = atomIndices;
    QVector3D center;
    float radius = 0.0f;
    getSelectedBounds(center, radius);
    if (m_scene)
        m_scene->fitToBounds(modelToWorld(center), radius);
}

void MoleculeViewer::fitAllInView()
{
    if (m_scene)
        m_scene->fitToBounds(m_scene->sceneCenter(), m_scene->sceneExtent());
}

// ---------------------------------------------------------------------------
// Appearance / effects (now actually wired, vs the former Qt3D stubs)
// ---------------------------------------------------------------------------
void MoleculeViewer::setRenderingMode(RenderingMode mode)
{
    m_renderingMode = mode;
    if (m_scene)
        m_scene->setRenderingMode(static_cast<int>(mode));
    emit renderingModeChanged(mode);
}

void MoleculeViewer::setMaterialMode(MaterialMode mode) { m_materialMode = mode; }

void MoleculeViewer::setGlowIntensity(float intensity) { m_glowIntensity = qBound(1.0f, intensity, 2.0f); }

void MoleculeViewer::setChargeSource(ChargeSource source)
{
    if (m_chargeSource == source)
        return;
    m_chargeSource = source;
    emit chargeSourceChanged(source);
}

void MoleculeViewer::setChargeStatus(const QString& text)
{
    if (m_chargeStatus == text)
        return;
    m_chargeStatus = text;
    emit chargeStatusChanged(text);
}

void MoleculeViewer::setColorScheme(ColorScheme scheme)
{
    m_colorScheme = scheme;
    if (m_scene)
        m_scene->setColorScheme(static_cast<int>(scheme));
    emit colorSchemeChanged(scheme);
}

// Claude Generated 2026 - Per-atom overlay labels (element/type/index).
void MoleculeViewer::setAtomLabelMode(AtomLabel mode)
{
    m_atomLabelMode = mode;
    if (m_scene)
        m_scene->setLabelMode(static_cast<int>(mode));
    emit atomLabelModeChanged(static_cast<int>(mode));
}

void MoleculeViewer::setLabelSelectionOnly(bool on)
{
    if (m_scene)
        m_scene->setLabelSelectionOnly(on);
}

// Claude Generated 2026 - Hydrogen display quick toggle (All / Polar / None).
void MoleculeViewer::setHydrogenDisplay(HydrogenDisplay mode)
{
    if (m_hydrogenDisplay == mode)
        return;
    m_hydrogenDisplay = mode;
    pushVisibilityToScene();
    emit hydrogenDisplayChanged(static_cast<int>(mode));
}

void MoleculeViewer::cycleHydrogenDisplay()
{
    setHydrogenDisplay(static_cast<HydrogenDisplay>((static_cast<int>(m_hydrogenDisplay) + 1) % 3));
}

// Build mode shows every atom regardless of the chosen H display and hidden molecule
// kinds: the builder places, bonds and deletes atoms, and a hidden atom cannot be picked.
void MoleculeViewer::pushVisibilityToScene()
{
    if (!m_scene)
        return;
    const bool build = (m_mode == InteractionMode::Build);
    m_scene->setHydrogenDisplay(static_cast<int>(build ? HydrogenDisplay::All : m_hydrogenDisplay));
    m_scene->setHiddenMoleculeKinds(build ? QSet<QString>() : m_hiddenMoleculeKinds);
}

QVector<QPair<QString, int>> MoleculeViewer::moleculeKinds() const
{
    return m_scene ? m_scene->moleculeKinds() : QVector<QPair<QString, int>>();
}

void MoleculeViewer::setHiddenMoleculeKinds(const QSet<QString>& formulas)
{
    if (formulas == m_hiddenMoleculeKinds)
        return;
    m_hiddenMoleculeKinds = formulas;
    pushVisibilityToScene();
    emit hiddenMoleculeKindsChanged();
}

void MoleculeViewer::setBackgroundColor(const QColor& color)
{
    m_backgroundColor = color;
    if (m_scene)
        m_scene->setBackgroundColor(color);
}

void MoleculeViewer::setCornerLightEnabled(int index, bool on)
{
    if (index < 0 || index > 3)
        return;
    m_cornerLightEnabled[index] = on;
    if (m_scene)
        m_scene->setCornerLight(index, on);
}

bool MoleculeViewer::isCornerLightEnabled(int index) const
{
    return (index >= 0 && index < 4) ? m_cornerLightEnabled[index] : false;
}

void MoleculeViewer::setAtomTransparency(float alpha)
{
    m_atomTransparency = qBound(0.0f, alpha, 1.0f);
    if (m_scene)
        m_scene->setAtomTransparency(m_atomTransparency);
}

void MoleculeViewer::setAtomShininess(float shininess) { m_atomShininess = shininess; }

void MoleculeViewer::setAtomScaleFactor(float scale)
{
    m_atomScaleFactor = scale;
    if (m_scene)
        m_scene->setAtomScaleFactor(scale);
}

void MoleculeViewer::setBondThickness(float thickness)
{
    m_bondThickness = thickness;
    if (m_scene)
        m_scene->setBondThickness(thickness);
}

void MoleculeViewer::setFogEnabled(bool enabled)
{
    m_fogEnabled = enabled;
    if (m_scene)
        m_scene->setFog(enabled, m_fogIntensity);
}

void MoleculeViewer::setFogIntensity(float intensity)
{
    m_fogIntensity = qBound(0.0f, intensity, 1.0f);
    if (m_scene)
        m_scene->setFog(m_fogEnabled, m_fogIntensity);
}

void MoleculeViewer::setFogDistance(float distance)
{
    m_fogDistance = qBound(0.0f, distance, 1.0f);
    if (m_scene)
        m_scene->setFogDistance(m_fogDistance);
}

void MoleculeViewer::setSSAOEnabled(bool enabled)
{
    m_ssaoEnabled = enabled;
    if (m_scene)
        m_scene->setSsao(enabled, m_ssaoIntensity);
}
void MoleculeViewer::setSSAOIntensity(float intensity)
{
    m_ssaoIntensity = qBound(0.0f, intensity, 2.0f);
    if (m_scene)
        m_scene->setSsao(m_ssaoEnabled, m_ssaoIntensity);
}
void MoleculeViewer::setSSAORadius(float radius) { m_ssaoRadius = qBound(0.01f, radius, 0.2f); }
void MoleculeViewer::setSSAOBias(float bias) { m_ssaoBias = qBound(0.0f, bias, 0.1f); }

void MoleculeViewer::setBloomEnabled(bool enabled)
{
    m_bloomEnabled = enabled;
    if (m_scene)
        m_scene->setBloom(enabled);
}
void MoleculeViewer::setBloomThreshold(float threshold) { m_bloomThreshold = qBound(0.5f, threshold, 1.5f); }
void MoleculeViewer::setBloomIntensity(float intensity) { m_bloomIntensity = qBound(0.0f, intensity, 2.0f); }
void MoleculeViewer::setHDREnabled(bool enabled)
{
    m_hdrEnabled = enabled;
    if (m_scene)
        m_scene->setHdr(enabled);
}
void MoleculeViewer::setExposure(float exposure)
{
    m_exposure = qBound(0.5f, exposure, 3.0f);
    if (m_scene)
        m_scene->setExposure(m_exposure);
}

void MoleculeViewer::setRotationMode(int mode)
{
    m_rotationMode = (mode == 1) ? RotationMode::CameraOrbit : RotationMode::Model;
}

void MoleculeViewer::refreshVisualization()
{
    if (m_currentFrame >= 0 && m_currentFrame < m_trajectoryAtoms.size())
        syncSceneToController(m_currentFrame, /*resetCamera=*/false, /*fullRebuild=*/true);
}

// ---------------------------------------------------------------------------
// Simulation / picking compatibility hooks
// ---------------------------------------------------------------------------
void MoleculeViewer::setSimulationActive(bool on)
{
    m_simulationActive = on;
#ifdef QURCUMA_HAS_XR
    if (m_vr)
        m_vr->setSimulationActive(on);
#endif
    m_grabbedAtom = -1;
    if (m_scene) m_scene->setForceArrows({});
    // Claude Generated (Dec 2026) - the run's mouse gestures, in view mode (Edit/Build have their own hint)
    if (m_scene && m_mode == InteractionMode::None)
        m_scene->setEditHint(on ? tr("Running  ·  drag atom: pull  ·  Ctrl+Alt+click atom/bond: hold/release"
                                     "  ·  Ctrl/Shift+drag: box")
                                : QString());
    Qt::CursorShape shape = on ? Qt::SizeAllCursor : Qt::ArrowCursor;
    setViewportCursor(shape);
}

void MoleculeViewer::setPickingActive(bool /*active*/)
{
    // No-op: Quick3D picking is ray-based and always available.
}

void MoleculeViewer::ensurePickersForGrab()
{
    // No-op: ray picking works for instanced geometry of any size.
}

// ---------------------------------------------------------------------------
// Selection
// ---------------------------------------------------------------------------
void MoleculeViewer::selectAtom(int index, bool append)
{
    if (index < 0)
        return;
    selectAtoms({ index }, append);
}

// Claude Generated 2026 - Bulk select; shared by single-pick, fragment, paste, merge.
void MoleculeViewer::selectAtoms(const QVector<int>& indices, bool append)
{
    if (!append)
        m_selectedAtoms.clear();
    for (int idx : indices)
        if (idx >= 0 && !m_selectedAtoms.contains(idx))
            m_selectedAtoms.append(idx);
    if (m_selectionManager) {
        m_selectionManager->clearSelection();
        for (int a : m_selectedAtoms)
            m_selectionManager->selectAtom(a, true);
    }
    if (m_scene)
        m_scene->setSelection(m_selectedAtoms);
    updateVrStatus();
    emit selectionChanged(m_selectedAtoms);
}

// Claude Generated 2026 - Select the whole connected fragment containing seedAtom by
// BFS over the current frame's bond graph (what the user actually sees), reusing the
// force-injection adjacency builder.
void MoleculeViewer::selectFragment(int seedAtom, bool append)
{
    if (m_currentFrame < 0 || m_currentFrame >= m_trajectoryAtoms.size())
        return;
    if (seedAtom < 0 || seedAtom >= m_trajectoryAtoms[m_currentFrame].size())
        return;
    const QVector<Bond> bonds = (m_currentFrame < m_trajectoryBonds.size())
        ? m_trajectoryBonds[m_currentFrame] : QVector<Bond>{};
    const auto adjacency = forceinjector::buildAdjacency(
        m_trajectoryAtoms[m_currentFrame].size(), bonds);

    QVector<int> fragment;
    QSet<int> seen;
    QVector<int> queue{ seedAtom };
    seen.insert(seedAtom);
    while (!queue.isEmpty()) {
        const int a = queue.takeFirst();
        fragment.append(a);
        for (int nb : adjacency[a])
            if (!seen.contains(nb)) {
                seen.insert(nb);
                queue.append(nb);
            }
    }
    selectAtoms(fragment, append);
}

void MoleculeViewer::clearSelection()
{
    m_selectedAtoms.clear();
    if (m_selectionManager)
        m_selectionManager->clearSelection();
    if (m_scene)
        m_scene->setSelection(m_selectedAtoms);
    updateVrStatus();
    updateMeasurement(); // selection now empty -> clears the measurement display
}

// ===========================================================================
// Interaction modes. Claude Generated 2026.
// One exclusive mode (None/Edit/Measure/BondEdit/Build) replaces the former
// parallel bool/int flags with pairwise resets: every mode has its exit and
// entry code in exactly one place, so no mode can leave stale state or stale
// UI behind. The public setEditMode/setMeasurementMode/setBondEditMode remain
// as thin wrappers for the existing callers (bar toggles, Display panel).
// ===========================================================================
void MoleculeViewer::setInteractionMode(InteractionMode mode)
{
    if (m_mode == mode)
        return;
    const bool wasEdit = (m_mode == InteractionMode::Edit);

    // Exit code of the mode we are leaving.
    switch (m_mode) {
    case InteractionMode::Edit:
        m_movingSelection = false;
        m_emptyPressPending = false;
        m_collisionAtoms.clear();
        if (m_scene)
            m_scene->setCollisionAtoms({});
        emit collisionCountChanged(0);
        break;
    case InteractionMode::Measure:
        m_measurementMode = 0;
        updateMeasurement();  // clears the on-screen measurement
        emit measurementModeChanged(0);
        break;
    case InteractionMode::BondEdit:
        m_bondEditMode = 0;
        if (m_bondEditor)
            m_bondEditor->setEditMode(BondEditor::EditMode::None);
        emit bondEditModeChanged(0);
        break;
    case InteractionMode::Build:
        cancelFragmentCarry();  // a carried fragment does not survive the mode
        clearBuildBondPreview();
        m_buildDragFrom = -1;
        m_buildDragMoved = false;
        m_buildNavDrag = false;
        m_spaceNavHeld = false;
        m_collisionAtoms.clear();
        if (m_scene)
            m_scene->setCollisionAtoms({});
        emit collisionCountChanged(0);
        break;
    default:
        break;
    }

    m_mode = mode;
    if (m_scene)
        m_scene->setEditHint(QString());

    // Entry code of the new mode (sub-states like the measurement type or the
    // bond-edit action are set by the wrappers after the switch).
    switch (m_mode) {
    case InteractionMode::Edit:
        computeCollisions();   // show any pre-existing clashes immediately
        if (m_scene)
            m_scene->setEditHint(tr("Edit  ·  drag: move (Shift = depth)  ·  WASD/QE: rotate"
                                    "  ·  double-click: whole molecule"
                                    "  ·  Ctrl/Shift+drag: box-select"
                                    "  ·  Ctrl+Alt+click: hold atom/bond"));
        break;
    case InteractionMode::Build:
        m_buildSnapshotTimer.invalidate();  // first build edit snapshots immediately
        computeCollisions();
        updateBuildHint();
        break;
    default:
        break;
    }

    pushVisibilityToScene();  // entering/leaving Build switches the H override

    if (wasEdit != (m_mode == InteractionMode::Edit))
        emit editModeChanged(m_mode == InteractionMode::Edit);
    emit interactionModeChanged(m_mode);
}

void MoleculeViewer::setMeasurementMode(int mode)
{
    const int m = qBound(0, mode, 3);
    if (m == 0) {
        if (m_mode == InteractionMode::Measure)
            setInteractionMode(InteractionMode::None);  // exit path emits measurementModeChanged(0)
        return;
    }
    setInteractionMode(InteractionMode::Measure);
    if (m_measurementMode != m) {
        m_measurementMode = m;
        updateMeasurement(); // refresh the on-screen measurement for the new type
        emit measurementModeChanged(m_measurementMode);
    }
}

void MoleculeViewer::setBondEditMode(int mode)
{
    const int m = qBound(0, mode, 3);
    if (m == 0) {
        if (m_mode == InteractionMode::BondEdit)
            setInteractionMode(InteractionMode::None);  // exit path emits bondEditModeChanged(0)
        return;
    }
    setInteractionMode(InteractionMode::BondEdit);
    if (m_bondEditMode != m) {
        m_bondEditMode = m;
        if (m_bondEditor) {
            BondEditor::EditMode editorMode;
            switch (m_bondEditMode) {
            case 1: editorMode = BondEditor::EditMode::AddBondMode; break;
            case 2: editorMode = BondEditor::EditMode::DeleteBondMode; break;
            case 3: editorMode = BondEditor::EditMode::ChangeBondMode; break;
            default: editorMode = BondEditor::EditMode::None;
            }
            m_bondEditor->setEditMode(editorMode);
        }
        emit bondEditModeChanged(m_bondEditMode);
    }
    // Claude Generated 2026 - The bond tools had no on-screen hint.
    if (m_scene) {
        const QString what = (m_bondEditMode == 1) ? tr("add a bond")
            : (m_bondEditMode == 2) ? tr("delete a bond") : tr("cycle the bond order");
        m_scene->setEditHint(tr("Bonds  ·  click two atoms to %1  ·  Esc: back to View").arg(what));
    }
}

// Structure editing (Explore-mode "Edit" toggle): direct coordinate editing —
// select atoms/molecules, move, copy/paste, merge a file, with collision
// feedback. Distinct from the simulation grab-force, which injects forces into
// a running MD/Opt rather than mutating stored geometry.
void MoleculeViewer::setEditMode(bool on)
{
    if (on)
        setInteractionMode(InteractionMode::Edit);
    else if (m_mode == InteractionMode::Edit)
        setInteractionMode(InteractionMode::None);
}

// ===========================================================================
// Molecule builder (Build mode). Claude Generated 2026.
// Click empty space = place an atom of the current element at the selection's
// depth; click an atom = attach a bonded atom along its free valence at
// covalent distance; drag atom -> atom = add a bond / cycle its order.
// ===========================================================================
void MoleculeViewer::setBuildMode(bool on)
{
    if (on)
        setInteractionMode(InteractionMode::Build);
    else if (m_mode == InteractionMode::Build)
        setInteractionMode(InteractionMode::None);
}

void MoleculeViewer::setBuildElement(const QString& symbol)
{
    if (symbol.isEmpty() || m_buildElement == symbol)
        return;
    m_buildElement = symbol;
    if (buildMode())
        updateBuildHint();
    emit buildElementChanged(m_buildElement);
}

void MoleculeViewer::updateBuildHint()
{
    if (m_scene)
        m_scene->setEditHint(tr("Build [%1]  ·  click: place / change element"
                                "  ·  drag: move (Shift: depth) — near an atom it bonds,"
                                " distance or keys 1/2/3 set the order"
                                "  ·  middle-click: attach  ·  right-click: delete"
                                "  ·  Ctrl/Space+drag: rotate"
                                "  ·  Ctrl+Alt+click: hold atom/bond"
                                "  ·  H C N O S P F L(Cl) R(Br): element")
                                 .arg(m_buildElement));
}

// One undo snapshot per 5 s of rapid edits: placing a chain atom-by-atom or
// nudging a selection stays a single Snapshots entry instead of one per input.
void MoleculeViewer::requestCoalescedSnapshot(const QString& label)
{
    if (!m_buildSnapshotTimer.isValid() || m_buildSnapshotTimer.elapsed() > 5000) {
        emit editSnapshotRequested(label);
        m_buildSnapshotTimer.start();
    }
}

void MoleculeViewer::requestBuildSnapshot()
{
    requestCoalescedSnapshot(tr("Before build edits"));
}

// Where a new substituent has the most room: opposite the average of the unit
// vectors to the bonded neighbours. No neighbours -> +X; neighbours that cancel
// (linear/symmetric coordination) -> any direction perpendicular to the first.
QVector3D MoleculeViewer::freeValenceDirection(int atomIndex) const
{
    if (m_currentFrame < 0 || m_currentFrame >= m_trajectoryAtoms.size())
        return QVector3D(1, 0, 0);
    const QVector<Atom>& atoms = m_trajectoryAtoms[m_currentFrame];
    if (atomIndex < 0 || atomIndex >= atoms.size())
        return QVector3D(1, 0, 0);
    QVector3D sum;
    QVector3D firstDir;
    int neighbours = 0;
    if (m_currentFrame < m_trajectoryBonds.size()) {
        for (const Bond& b : m_trajectoryBonds[m_currentFrame]) {
            int other = -1;
            if (b.atom1 == atomIndex)
                other = b.atom2;
            else if (b.atom2 == atomIndex)
                other = b.atom1;
            if (other < 0 || other >= atoms.size())
                continue;
            const QVector3D d = (atoms[other].position - atoms[atomIndex].position).normalized();
            if (neighbours == 0)
                firstDir = d;
            sum += d;
            ++neighbours;
        }
    }
    if (neighbours == 0)
        return QVector3D(1, 0, 0);
    QVector3D dir = -sum;
    if (dir.length() < 1e-3f) {
        QVector3D perp = QVector3D::crossProduct(firstDir, QVector3D(0, 0, 1));
        if (perp.length() < 1e-3f)
            perp = QVector3D::crossProduct(firstDir, QVector3D(0, 1, 0));
        return perp.normalized();
    }
    return dir.normalized();
}

// Append one atom (optionally bonded to an existing one) with the full
// post-mutation canon, so table/text/NCI/fragments/clashes stay current.
int MoleculeViewer::addAtomAt(const QVector3D& modelPos, const QString& element, int bondTo)
{
    Atom atom;
    atom.position = modelPos;
    atom.element = element;

    if (m_trajectoryAtoms.isEmpty()) {
        emit editSnapshotRequested(tr("Before first atom"));  // empty scene, undoable
        // Claude Generated 2026 - Seed the scene WITHOUT the camera reset a normal
        // load performs (addMolecule would recentre), so the first built atom
        // stays under the cursor instead of jumping to the screen centre.
        m_trajectoryAtoms.append(QVector<Atom>{ atom });
        m_trajectoryBonds.append(QVector<Bond>{});
        m_frameCount = 1;
        m_currentFrame = 0;
        m_moleculeCenter = modelPos;
        m_moleculeRadius = 10.0f;
        if (m_frameControlWidget)
            m_frameControlWidget->setVisible(false);
        if (m_playbackWidget)
            m_playbackWidget->setVisible(false);
        if (m_bondEditor)
            m_bondEditor->setAtoms(m_trajectoryAtoms[0]);
        if (m_perfOpt)
            m_perfOpt->setAtomCount(1);
        syncSceneToController(0, /*resetCamera=*/false, /*fullRebuild=*/true, /*keepView=*/true);
        selectAtoms({ 0 }, false);
        buildForceAdjacency();
        computeCollisions();
        onStructureChanged();
        emit moleculeUpdated(m_trajectoryAtoms[0], m_trajectoryBonds[0]);
        return 0;
    }
    if (!canEditStructure()) {
        qWarning() << "addAtomAt: structure edits need a single frame and no running simulation";
        return -1;
    }
    requestBuildSnapshot();
    QVector<Atom>& atoms = m_trajectoryAtoms[m_currentFrame];
    const int index = atoms.size();
    atoms.append(atom);
    if (m_currentFrame >= m_trajectoryBonds.size())
        m_trajectoryBonds.resize(m_currentFrame + 1);
    if (bondTo >= 0 && bondTo < index)
        m_trajectoryBonds[m_currentFrame].append({ bondTo, index, 1 });

    if (m_bondEditor)
        m_bondEditor->setAtoms(atoms);
    if (m_perfOpt)
        m_perfOpt->setAtomCount(atoms.size());
    syncSceneToController(m_currentFrame, /*resetCamera=*/false, /*fullRebuild=*/true, /*keepView=*/true);
    selectAtoms({ index }, /*append=*/false);
    buildForceAdjacency();
    invalidateNciTopology();
    emit fragmentsChanged();
    refreshNciOverlay();
    computeCollisions();
    onStructureChanged();
    emit moleculeUpdated(atoms, getCurrentFrameBonds());
    return index;
}

void MoleculeViewer::placeAtomAtScreen(const QPoint& pos)
{
    // Depth reference: the selection's centroid keeps consecutive placements in
    // one plane; without a selection, the molecule centre; on an empty scene the
    // origin (the default camera looks at it, so the mapping matches the view).
    QVector3D depthRef(0, 0, 0);
    const bool haveAtoms = !m_trajectoryAtoms.isEmpty()
        && m_currentFrame < m_trajectoryAtoms.size()
        && !m_trajectoryAtoms[m_currentFrame].isEmpty();
    if (haveAtoms)
        depthRef = m_selectedAtoms.isEmpty() ? m_moleculeCenter : selectionCentroidLocal();
    QVector3D p = depthRef;
    if (m_scene && m_container)
        p = m_scene->screenToModelPoint(pos.x(), pos.y(), depthRef,
            m_container->width(), m_container->height());
    addAtomAt(p, m_buildElement);
}

void MoleculeViewer::buildAttachAtom(int atomIndex)
{
    if (m_currentFrame < 0 || m_currentFrame >= m_trajectoryAtoms.size())
        return;
    const QVector<Atom>& atoms = m_trajectoryAtoms[m_currentFrame];
    if (atomIndex < 0 || atomIndex >= atoms.size())
        return;
    const QVector3D dir = freeValenceDirection(atomIndex);
    const float dist = elem::covalentRadius(atoms[atomIndex].element)
        + elem::covalentRadius(m_buildElement);
    addAtomAt(atoms[atomIndex].position + dir * dist, m_buildElement, atomIndex);
}

void MoleculeViewer::setUnitCell(const QVector3D& origin, const QVector3D& a,
    const QVector3D& b, const QVector3D& c, int na, int nb, int nc)
{
    if (m_scene)
        m_scene->setUnitCell(origin, a, b, c, na, nb, nc);
}

void MoleculeViewer::clearUnitCell()
{
    if (m_scene)
        m_scene->clearUnitCell();
}

void MoleculeViewer::setUnitCellShown(bool on)
{
    if (m_scene)
        m_scene->setUnitCellShown(on);
}

void MoleculeViewer::setAtomEllipsoids(const QVector<moldata::Ellipsoid>& ellipsoids)
{
    if (m_scene)
        m_scene->setAtomEllipsoids(ellipsoids);
}

// Claude Generated 2026 - A displacement ellipsoid at probability p encloses the
// atom's position with probability p. For a 3D Gaussian that is the surface at
// Mahalanobis radius c with P(chi^2_3 <= c^2) = p, i.e.
//   p = erf(c / sqrt 2) - sqrt(2/pi) c exp(-c^2 / 2)
// (c = 1.5382 for the usual 50 %). Solved by bisection; the RMS axes are scaled
// by c.
void MoleculeViewer::setEllipsoidDisplay(bool on, double probability)
{
    const double p = qBound(0.01, probability, 0.999);
    double lo = 0.0, hi = 6.0;
    for (int i = 0; i < 60; ++i) {
        const double c = 0.5 * (lo + hi);
        const double cdf = std::erf(c / std::sqrt(2.0))
            - std::sqrt(2.0 / M_PI) * c * std::exp(-0.5 * c * c);
        (cdf < p ? lo : hi) = c;
    }
    if (m_scene)
        m_scene->setEllipsoidDisplay(on, float(0.5 * (lo + hi)));
}

// Claude Generated 2026 - Empty the scene for a fresh build. The camera is left
// alone deliberately: the next placed atom then lands under the cursor.
void MoleculeViewer::newScene()
{
    if (!m_trajectoryAtoms.isEmpty())
        emit editSnapshotRequested(tr("Before new scene"));
    stopAnimation();
    m_trajectoryAtoms.clear();
    m_trajectoryBonds.clear();
    m_frameCount = 0;
    m_currentFrame = 0;
    m_selectedAtoms.clear();
    if (m_selectionManager)
        m_selectionManager->clearSelection();
    m_collisionAtoms.clear();
    m_buildDragFrom = -1;
    m_buildPreviewA = -1;
    m_buildPreviewB = -1;
    m_nciResult.contacts.clear();
    m_nciResult.summary.clear();
    if (m_frameControlWidget)
        m_frameControlWidget->setVisible(false);
    if (m_playbackWidget)
        m_playbackWidget->setVisible(false);
    if (m_bondEditor)
        m_bondEditor->setAtoms({});
    if (m_perfOpt)
        m_perfOpt->setAtomCount(0);
    if (m_scene) {
        m_scene->clear();
        m_scene->setCollisionAtoms({});
        m_scene->setFlashAtoms({});
        m_scene->setMeasurement({}, QString());
    }
    clearOverlays();        // stale RMSD overlays would survive the clear
    refreshNciOverlay();    // pushes the now-empty contact list to the renderer
    invalidateNciTopology();
    emit fragmentsChanged();
    emit selectionChanged(m_selectedAtoms);
    emit collisionCountChanged(0);
    emit moleculeUpdated({}, {});
}

// Claude Generated 2026 - Insert a library fragment as its own molecule next to
// the loaded structure; appendMolecule selects it and (outside Build mode)
// starts Edit-mode placement.
void MoleculeViewer::insertFragment(const build::Fragment& fragment)
{
    QVector<Atom> shifted = fragment.atoms;
    if (!m_trajectoryAtoms.isEmpty()
        && m_currentFrame < m_trajectoryAtoms.size()
        && !m_trajectoryAtoms[m_currentFrame].isEmpty()) {
        const QVector3D offset = m_moleculeCenter
            + QVector3D(m_moleculeRadius + 2.5f, 0, 0);
        for (Atom& a : shifted)
            a.position += offset;
    }
    appendMolecule(shifted, fragment.bonds, /*startPlacement=*/!buildMode());
}

// Claude Generated 2026 - Dock a substituent fragment: the fragment's open
// valence (free direction of its attach atom) is rotated to point toward the
// target's free valence; an H on the target that already points that way is
// consumed (as in a condensation drawing), then the connecting bond is added.
// Claude Generated 2026 - Single-atom removal with bond reindexing. No snapshot,
// no notifications: callers batch removals and run the canon themselves.
void MoleculeViewer::removeAtomAt(int index)
{
    if (m_currentFrame < 0 || m_currentFrame >= m_trajectoryAtoms.size())
        return;
    QVector<Atom>& atoms = m_trajectoryAtoms[m_currentFrame];
    if (index < 0 || index >= atoms.size())
        return;
    atoms.remove(index);
    if (m_currentFrame < m_trajectoryBonds.size()) {
        QVector<Bond>& bonds = m_trajectoryBonds[m_currentFrame];
        for (int i = bonds.size() - 1; i >= 0; --i) {
            if (bonds[i].atom1 == index || bonds[i].atom2 == index) {
                bonds.remove(i);
                continue;
            }
            if (bonds[i].atom1 > index)
                --bonds[i].atom1;
            if (bonds[i].atom2 > index)
                --bonds[i].atom2;
        }
    }
}

// Claude Generated 2026 - Where a substituent docks: an unsaturated target uses
// its free valence; a saturated one must give up an H, and the one closest to
// the approach direction is chosen — so the fragment replaces the H on the side
// the user brings it in from.
QVector3D MoleculeViewer::dockDirection(int target, const QVector3D& preferredDir,
    int* sacrificialH, int preferH) const
{
    if (sacrificialH)
        *sacrificialH = -1;
    if (m_currentFrame < 0 || m_currentFrame >= m_trajectoryAtoms.size())
        return QVector3D(1, 0, 0);
    const QVector<Atom>& atoms = m_trajectoryAtoms[m_currentFrame];
    if (target < 0 || target >= atoms.size())
        return QVector3D(1, 0, 0);
    const QVector<Bond> bonds = getCurrentFrameBonds();
    int neighbours = 0;
    for (const Bond& b : bonds)
        if (b.atom1 == target || b.atom2 == target)
            ++neighbours;
    if (build::openValence(target, atoms, bonds) > 0) {
        // A bare atom has no preferred side — dock on the side the user brings
        // the fragment in from (fixed +x here made the preview fight the mouse).
        if (neighbours == 0)
            return preferredDir.lengthSquared() > 1e-6f ? preferredDir.normalized()
                                                        : QVector3D(1, 0, 0);
        return freeValenceDirection(target);
    }
    int bestH = -1;
    float bestScore = -2.0f;
    for (const Bond& b : bonds) {
        int other = -1;
        if (b.atom1 == target)
            other = b.atom2;
        else if (b.atom2 == target)
            other = b.atom1;
        if (other < 0 || other >= atoms.size()
            || atoms[other].element != QLatin1String("H"))
            continue;
        const QVector3D d = (atoms[other].position - atoms[target].position).normalized();
        // Hysteresis, not a lock: the currently previewed H keeps a small edge,
        // so the choice follows the mouse but does not flip on near-ties.
        const float score = QVector3D::dotProduct(d, preferredDir)
            + (other == preferH ? 0.15f : 0.0f);
        if (score > bestScore) {
            bestScore = score;
            bestH = other;
        }
    }
    if (bestH >= 0) {
        if (sacrificialH)
            *sacrificialH = bestH;
        return (atoms[bestH].position - atoms[target].position).normalized();
    }
    return freeValenceDirection(target);
}

// Claude Generated 2026 - Docking pose: align the fragment's attachment axis
// (attach -> Xx) onto the target's free valence, then scan the remaining degree
// of freedom (roll about the new bond axis, 30-degree steps) and keep the pose
// whose closest fragment/scene atom pair is farthest apart - the fragment turns
// away from whatever it would otherwise collide with.
QQuaternion MoleculeViewer::dockRotation(const QVector3D& dirF, const QVector3D& dirT,
    const QVector3D& anchor, const QVector<QVector3D>& offsets,
    const QVector<int>& ignoreSceneAtoms) const
{
    const QQuaternion align = QQuaternion::rotationTo(dirF, -dirT);
    if (offsets.isEmpty() || m_currentFrame < 0 || m_currentFrame >= m_trajectoryAtoms.size())
        return align;
    const QVector<Atom>& atoms = m_trajectoryAtoms[m_currentFrame];
    QQuaternion best = align;
    float bestClearance = -1.0f;
    for (int deg = 0; deg < 360; deg += 30) {
        const QQuaternion q = QQuaternion::fromAxisAndAngle(-dirT, float(deg)) * align;
        float clearance = 1e9f;
        for (const QVector3D& offset : offsets) {
            const QVector3D pos = anchor + q.rotatedVector(offset);
            for (int i = 0; i < atoms.size(); ++i) {
                if (ignoreSceneAtoms.contains(i))
                    continue;
                clearance = qMin(clearance, (atoms[i].position - pos).length());
            }
        }
        if (clearance > bestClearance) {
            bestClearance = clearance;
            best = q;
        }
    }
    return best;
}

void MoleculeViewer::attachFragment(const build::Fragment& fragment, int targetAtom,
    const QVector3D& approachHint)
{
    if (fragment.attachAtom < 0) {
        insertFragment(fragment);
        return;
    }
    if (m_currentFrame < 0 || m_currentFrame >= m_trajectoryAtoms.size())
        return;
    if (!canEditStructure()) {
        qWarning() << "attachFragment: structure edits need a single frame and no running simulation";
        return;
    }
    QVector<Atom>& atoms = m_trajectoryAtoms[m_currentFrame];
    if (targetAtom < 0 || targetAtom >= atoms.size())
        return;
    emit editSnapshotRequested(tr("Before attach fragment"));
    if (m_currentFrame >= m_trajectoryBonds.size())
        m_trajectoryBonds.resize(m_currentFrame + 1);
    QVector<Bond>& bonds = m_trajectoryBonds[m_currentFrame];

    // Docking direction: free valence, or (saturated target) the direction of
    // the sacrificial H nearest the approach — the carry preview passes the side
    // the user brings the fragment in from, so preview and commit agree.
    const QVector3D preferred = (approachHint.lengthSquared() > 1e-6f)
        ? approachHint.normalized()
        : freeValenceDirection(targetAtom);
    int hIndex = -1;
    const QVector3D dirT = dockDirection(targetAtom, preferred, &hIndex);
    if (hIndex >= 0) {
        removeAtomAt(hIndex);
        if (targetAtom > hIndex)
            --targetAtom;
    }

    // Fixed bonding site: the fragment's "Xx" attachment-point atom (curcuma
    // polymerbuild convention) defines the bond direction; it is consumed by the
    // docking. Fragments without one fall back to the free-valence estimate.
    int xxLocal = -1;
    for (int i = 0; i < fragment.atoms.size(); ++i)
        if (fragment.atoms[i].element == QLatin1String("Xx")) {
            xxLocal = i;
            break;
        }
    const QVector3D attachLocal = fragment.atoms[fragment.attachAtom].position;
    QVector3D dirF(1, 0, 0);
    if (xxLocal >= 0) {
        dirF = (fragment.atoms[xxLocal].position - attachLocal).normalized();
    } else {
        QVector3D sum;
        for (const Bond& b : fragment.bonds) {
            int other = -1;
            if (b.atom1 == fragment.attachAtom)
                other = b.atom2;
            else if (b.atom2 == fragment.attachAtom)
                other = b.atom1;
            if (other >= 0 && other < fragment.atoms.size())
                sum += (fragment.atoms[other].position - attachLocal).normalized();
        }
        if (sum.lengthSquared() > 1e-6f)
            dirF = (-sum).normalized();
    }

    // Put the attach atom at covalent-bond distance along the target's valence
    // and pick the docking pose with the most clearance (dockRotation).
    const float dist = elem::covalentRadius(atoms[targetAtom].element)
        + elem::covalentRadius(fragment.atoms[fragment.attachAtom].element);
    const QVector3D anchor = atoms[targetAtom].position + dirT * dist;
    QVector<QVector3D> offsets;
    for (int i = 0; i < fragment.atoms.size(); ++i)
        if (i != fragment.attachAtom && i != xxLocal)
            offsets.append(fragment.atoms[i].position - attachLocal);
    const QQuaternion rot = dockRotation(dirF, dirT, anchor, offsets, { targetAtom });

    // Append the fragment WITHOUT its Xx; remap the internal bond indices.
    const int base = atoms.size();
    QVector<int> map(fragment.atoms.size(), -1);
    for (int i = 0; i < fragment.atoms.size(); ++i) {
        if (i == xxLocal)
            continue;
        map[i] = int(atoms.size());
        Atom copy = fragment.atoms[i];
        copy.position = anchor + rot.rotatedVector(fragment.atoms[i].position - attachLocal);
        atoms.append(copy);
    }
    for (const Bond& fb : fragment.bonds)
        if (map[fb.atom1] >= 0 && map[fb.atom2] >= 0)
            bonds.append({ map[fb.atom1], map[fb.atom2], fb.bondOrder });
    bonds.append({ targetAtom, map[fragment.attachAtom], 1 });

    if (m_bondEditor)
        m_bondEditor->setAtoms(atoms);
    if (m_perfOpt)
        m_perfOpt->setAtomCount(atoms.size());
    syncSceneToController(m_currentFrame, /*resetCamera=*/false, /*fullRebuild=*/true, /*keepView=*/true);
    QVector<int> added;
    for (int i = base; i < atoms.size(); ++i)
        added.append(i);
    selectAtoms(added, /*append=*/false);
    buildForceAdjacency();
    invalidateNciTopology();
    emit fragmentsChanged();
    refreshNciOverlay();
    computeCollisions();
    onStructureChanged();
    emit moleculeUpdated(atoms, getCurrentFrameBonds());
}

// Claude Generated 2026 - Live bond preview helpers: while a build drag hovers a
// target atom, the bond that release will create is inserted as a REAL bond so
// the user sees exactly what forms; it is removed when the drag leaves the
// target or ends. Only the bond list is pushed (no bounds/camera change).
void MoleculeViewer::pushBondsToScene()
{
    if (!m_scene || m_currentFrame < 0 || m_currentFrame >= m_trajectoryBonds.size())
        return;
    const QVector<Bond>& bonds = m_trajectoryBonds[m_currentFrame];
    QVector<SceneController::BondDatum> sb;
    sb.reserve(bonds.size());
    for (const Bond& b : bonds)
        sb.append({ b.atom1, b.atom2, b.bondOrder });
    m_scene->updateBonds(sb);
}

// Claude Generated 2026 - Proximity-based bond intent: the nearest atom within
// kBuildBondFormFactor * (rcov_a + rcov_b) that `from` is not yet bonded to.
// The live preview bond itself is ignored, otherwise the current target would
// count as "already bonded" and the intent would flicker off every move.
// Claude Generated 2026 - Keys 1/2/3 while a bond preview is on screen force
// that order immediately (the distance rule takes over again for the next bond).
void MoleculeViewer::setForcedBondOrder(int order)
{
    m_buildForcedOrder = qBound(1, order, 3);
    if (m_buildPreviewA < 0 || m_currentFrame < 0 || m_currentFrame >= m_trajectoryBonds.size())
        return;
    QVector<Bond>& bonds = m_trajectoryBonds[m_currentFrame];
    for (int i = bonds.size() - 1; i >= 0; --i)
        if ((bonds[i].atom1 == m_buildPreviewA && bonds[i].atom2 == m_buildPreviewB)
            || (bonds[i].atom1 == m_buildPreviewB && bonds[i].atom2 == m_buildPreviewA)) {
            if (bonds[i].bondOrder != m_buildForcedOrder) {
                bonds[i].bondOrder = m_buildForcedOrder;
                pushBondsToScene();
            }
            break;
        }
}

int MoleculeViewer::nearestBondableAtom(int from, const QVector<int>& exclude) const
{
    if (m_currentFrame < 0 || m_currentFrame >= m_trajectoryAtoms.size())
        return -1;
    const QVector<Atom>& atoms = m_trajectoryAtoms[m_currentFrame];
    if (from < 0 || from >= atoms.size())
        return -1;
    const QVector<Bond> bonds = (m_currentFrame < m_trajectoryBonds.size())
        ? m_trajectoryBonds[m_currentFrame]
        : QVector<Bond>();
    const float rFrom = elem::covalentRadius(atoms[from].element);
    int best = -1;
    float bestDist = 1e9f;
    for (int i = 0; i < atoms.size(); ++i) {
        if (i == from || exclude.contains(i))
            continue;
        const float d = (atoms[i].position - atoms[from].position).length();
        const float form = (rFrom + elem::covalentRadius(atoms[i].element)) * kBuildBondFormFactor;
        if (d >= form || d >= bestDist)
            continue;
        bool bonded = false;
        for (const Bond& b : bonds) {
            if ((b.atom1 == from && b.atom2 == i) || (b.atom1 == i && b.atom2 == from)) {
                if (from == m_buildPreviewA && i == m_buildPreviewB)
                    continue;  // the preview bond does not count
                bonded = true;
                break;
            }
        }
        if (bonded)
            continue;
        best = i;
        bestDist = d;
    }
    return best;
}

void MoleculeViewer::clearBuildBondPreview()
{
    m_buildForcedOrder = 0;  // a forced order lives only as long as its preview
    m_dockPreviewH = -1;
    if (m_buildPreviewA < 0)
        return;
    if (m_currentFrame >= 0 && m_currentFrame < m_trajectoryBonds.size()) {
        QVector<Bond>& bonds = m_trajectoryBonds[m_currentFrame];
        for (int i = bonds.size() - 1; i >= 0; --i)
            if ((bonds[i].atom1 == m_buildPreviewA && bonds[i].atom2 == m_buildPreviewB)
                || (bonds[i].atom1 == m_buildPreviewB && bonds[i].atom2 == m_buildPreviewA)) {
                bonds.remove(i);
                break;
            }
        pushBondsToScene();
    }
    m_buildPreviewA = -1;
    m_buildPreviewB = -1;
}

// ===========================================================================
// Fragment carry: the fragment hangs on the mouse until it is dropped.
// Claude Generated 2026.
// ===========================================================================
void MoleculeViewer::startFragmentCarry(const build::Fragment& fragment)
{
    cancelFragmentCarry();
    if (!buildMode())
        setBuildMode(true);
    if (!m_trajectoryAtoms.isEmpty() && !canEditStructure())
        return;  // insertFragment would refuse anyway (multi-frame or running simulation)
    insertFragment(fragment);  // snapshot + append + select
    if (m_selectedAtoms.size() != fragment.atoms.size())
        return;  // insertion did not happen
    m_carryAtoms = m_selectedAtoms;
    m_carryAttach = (fragment.attachAtom >= 0)
        ? m_carryAtoms.value(fragment.attachAtom, -1)
        : -1;
    m_carryFragment = &fragment;
    // Capture the library pose once: the live pose (cursor-follow or docked
    // preview) is recomputed from these offsets every move, so switching between
    // the two never accumulates drift.
    m_carryOffsets.clear();
    m_carryXxSlot = -1;
    m_carryDirF = QVector3D();
    QVector3D base;
    if (fragment.attachAtom >= 0) {
        base = fragment.atoms[fragment.attachAtom].position;
    } else {
        for (const Atom& a : fragment.atoms)
            base += a.position;
        base /= float(fragment.atoms.size());
    }
    for (int i = 0; i < fragment.atoms.size(); ++i) {
        m_carryOffsets.append(fragment.atoms[i].position - base);
        if (fragment.atoms[i].element == QLatin1String("Xx"))
            m_carryXxSlot = i;
    }
    if (m_carryXxSlot >= 0 && fragment.attachAtom >= 0)
        m_carryDirF = m_carryOffsets[m_carryXxSlot].normalized();
    m_carryRot = QQuaternion();
    m_carryActive = true;
    if (m_scene)
        m_scene->setEditHint(tr("Carrying %1  ·  move: position it"
                                "  ·  near an atom: bond preview"
                                "  ·  click: drop  ·  Shift+click: drop a copy & keep carrying"
                                "  ·  right-click/Esc: cancel")
                                 .arg(fragment.name));
    // Claude Generated 2026 - Move it under the cursor immediately (same event,
    // before the next rendered frame) — otherwise the fragment is briefly
    // visible at its insertion position until the first mouse move. A cursor
    // outside the viewport (dropdown menu) is clamped to the viewport edge.
    if (m_container) {
        QPoint pos = m_container->mapFromGlobal(QCursor::pos());
        pos.setX(qBound(0, pos.x(), qMax(1, m_container->width())));
        pos.setY(qBound(0, pos.y(), qMax(1, m_container->height())));
        updateFragmentCarry(pos);
    }
}

// Translate the carried group so its centroid sits under the cursor, and show
// the bond its attach atom would form with the nearest unbonded neighbour.
void MoleculeViewer::updateFragmentCarry(const QPoint& pos)
{
    if (!m_carryActive || !m_scene || !m_container
        || m_currentFrame < 0 || m_currentFrame >= m_trajectoryAtoms.size()
        || m_carryOffsets.size() != m_carryAtoms.size())
        return;
    QVector<Atom>& atoms = m_trajectoryAtoms[m_currentFrame];
    QVector3D centroidNow;
    for (int idx : m_carryAtoms) {
        if (idx < 0 || idx >= atoms.size())
            return;  // structure changed under us — safety net
        centroidNow += atoms[idx].position;
    }
    centroidNow /= float(m_carryAtoms.size());
    const QVector3D cursorPt = m_scene->screenToModelPoint(pos.x(), pos.y(), centroidNow,
        m_container->width(), m_container->height());

    // Free-follow pose: library orientation with the centroid under the cursor.
    QVector3D centroidOffset;
    for (const QVector3D& off : m_carryOffsets)
        centroidOffset += off;
    centroidOffset /= float(m_carryOffsets.size());
    const int attachSlot = m_carryAtoms.indexOf(m_carryAttach);
    // Free pose keeps the orientation the fragment currently shows (a docked
    // orientation survives leaving the target instead of resetting).
    const QVector3D freeAttachPos = cursorPt
        + m_carryRot.rotatedVector((attachSlot >= 0 ? m_carryOffsets[attachSlot] : QVector3D())
            - centroidOffset);

    // Bond target: evaluated from the free-follow attach position (the cursor
    // decides), so a docked preview never sticks to its target on its own.
    // Sticky: the current preview target survives while it stays within 115 %
    // of the forming distance — otherwise near-equidistant candidates make the
    // preview flip back and forth on every mouse move.
    int target = -1;
    if (m_carryAttach >= 0) {
        const float rAttach = elem::covalentRadius(atoms[m_carryAttach].element);
        if (m_buildPreviewB >= 0 && m_buildPreviewB < atoms.size()
            && !m_carryAtoms.contains(m_buildPreviewB)) {
            const float d = (atoms[m_buildPreviewB].position - freeAttachPos).length();
            const float keep = (rAttach + elem::covalentRadius(atoms[m_buildPreviewB].element))
                * kBuildBondFormFactor * 1.15f;
            if (d < keep)
                target = m_buildPreviewB;
        }
        if (target < 0) {
            float bestDist = 1e9f;
            for (int i = 0; i < atoms.size(); ++i) {
                if (m_carryAtoms.contains(i))
                    continue;
                const float d = (atoms[i].position - freeAttachPos).length();
                const float form = (rAttach + elem::covalentRadius(atoms[i].element))
                    * kBuildBondFormFactor;
                if (d < form && d < bestDist) {
                    bestDist = d;
                    target = i;
                }
            }
        }
    }

    if (target >= 0 && m_dockPreviewEnabled && m_carryDirF.lengthSquared() > 1e-6f
        && attachSlot >= 0) {
        // Claude Generated 2026 - LIVE docking preview: show the final pose
        // (alignment + clearance-optimal roll + covalent distance) while still
        // carrying, exactly as the drop will commit it.
        const QVector3D targetPos = atoms[target].position;
        QVector3D approach = freeAttachPos - targetPos;
        if (approach.lengthSquared() < 1e-6f)
            approach = QVector3D(1, 0, 0);
        approach.normalize();
        // The H choice follows the mouse; the small preferH bonus in
        // dockDirection prevents near-tie flips without locking the side.
        int hIdx = -1;
        const QVector3D dirT = dockDirection(target, approach, &hIdx,
            (target == m_buildPreviewB) ? m_dockPreviewH : -1);
        m_dockPreviewH = hIdx;
        const float dist = elem::covalentRadius(atoms[target].element)
            + elem::covalentRadius(atoms[m_carryAttach].element);
        const QVector3D anchor = targetPos + dirT * dist;
        QVector<QVector3D> dockOffsets;
        for (int slot = 0; slot < m_carryOffsets.size(); ++slot)
            if (slot != attachSlot && slot != m_carryXxSlot)
                dockOffsets.append(m_carryOffsets[slot] - m_carryOffsets[attachSlot]);
        QVector<int> ignore = m_carryAtoms;
        ignore.append(target);
        if (hIdx >= 0)
            ignore.append(hIdx);
        const QQuaternion rot = dockRotation(m_carryDirF, dirT, anchor, dockOffsets, ignore);
        m_carryRot = rot;  // leaving the target keeps this orientation
        for (int slot = 0; slot < m_carryAtoms.size(); ++slot) {
            const int idx = m_carryAtoms[slot];
            if (slot == m_carryXxSlot)
                atoms[idx].position = anchor;  // hide the Xx inside the attach atom
            else
                atoms[idx].position = anchor
                    + rot.rotatedVector(m_carryOffsets[slot] - m_carryOffsets[attachSlot]);
        }
        m_scene->setHoverAtom(target);
        if (target != m_buildPreviewB) {
            clearBuildBondPreview();
            if (m_currentFrame >= m_trajectoryBonds.size())
                m_trajectoryBonds.resize(m_currentFrame + 1);
            m_trajectoryBonds[m_currentFrame].append({ m_carryAttach, target, 1 });
            m_buildPreviewA = m_carryAttach;
            m_buildPreviewB = target;
            pushBondsToScene();
        }
    } else if (target >= 0) {
        // Dock preview disabled: keep the cursor-follow pose, just show the bond.
        for (int slot = 0; slot < m_carryAtoms.size(); ++slot)
            atoms[m_carryAtoms[slot]].position = cursorPt
                + m_carryRot.rotatedVector(m_carryOffsets[slot] - centroidOffset);
        m_scene->setHoverAtom(target);
        if (target != m_buildPreviewB) {
            clearBuildBondPreview();
            if (m_currentFrame >= m_trajectoryBonds.size())
                m_trajectoryBonds.resize(m_currentFrame + 1);
            m_trajectoryBonds[m_currentFrame].append({ m_carryAttach, target, 1 });
            m_buildPreviewA = m_carryAttach;
            m_buildPreviewB = target;
            pushBondsToScene();
        }
    } else {
        for (int slot = 0; slot < m_carryAtoms.size(); ++slot)
            atoms[m_carryAtoms[slot]].position = cursorPt
                + m_carryRot.rotatedVector(m_carryOffsets[slot] - centroidOffset);
        clearBuildBondPreview();
        m_scene->setHoverAtom(-1);
    }
    syncSceneToController(m_currentFrame, /*resetCamera=*/false, /*fullRebuild=*/false);
}

void MoleculeViewer::dropFragmentCarry(bool keepCarrying)
{
    if (!m_carryActive)
        return;
    // Commit exactly what the preview shows: a fresh search from the docked
    // pose could pick a DIFFERENT atom (the docked position may sit closer to
    // some bystander than to the previewed target).
    const int previewTarget = m_buildPreviewB;
    const int previewH = m_dockPreviewH;  // the sacrificial H the preview shows
    clearBuildBondPreview();
    const int attach = m_carryAttach;
    QVector<int> carried = m_carryAtoms;
    const build::Fragment* fragment = m_carryFragment;
    m_carryActive = false;
    m_carryAtoms.clear();
    m_carryAttach = -1;
    m_carryFragment = nullptr;
    if (m_scene)
        m_scene->setHoverAtom(-1);
    QVector<Atom>& atoms = m_trajectoryAtoms[m_currentFrame];
    int target = previewTarget;
    if (target < 0)
        target = (attach >= 0) ? nearestBondableAtom(attach, carried) : -1;
    if (target >= 0 && fragment && m_dockPreviewEnabled && previewTarget >= 0 && attach >= 0) {
        // Claude Generated 2026 - WYSIWYG commit: freeze exactly the previewed
        // pose. Nothing is recomputed — the atoms stay where the preview put
        // them, the Xx and the PREVIEWED sacrificial H are removed, the bond is
        // added. Any recomputation here re-introduced preview/commit mismatches.
        int xxGlobal = -1;
        for (int idx : carried)
            if (idx >= 0 && idx < atoms.size() && atoms[idx].element == QLatin1String("Xx"))
                xxGlobal = idx;
        QVector<int> doomed;
        if (xxGlobal >= 0)
            doomed.append(xxGlobal);
        if (previewH >= 0 && previewH < atoms.size())
            doomed.append(previewH);
        std::sort(doomed.begin(), doomed.end(), std::greater<int>());
        int attachIdx = attach;
        int targetIdx = target;
        for (int d : doomed) {
            removeAtomAt(d);
            if (attachIdx > d)
                --attachIdx;
            if (targetIdx > d)
                --targetIdx;
        }
        if (m_currentFrame >= m_trajectoryBonds.size())
            m_trajectoryBonds.resize(m_currentFrame + 1);
        m_trajectoryBonds[m_currentFrame].append({ targetIdx, attachIdx, 1 });
        QVector<int> keep;
        for (int idx : carried) {
            if (idx == xxGlobal)
                continue;
            int j = idx;
            for (int d : doomed)
                if (j > d)
                    --j;
            keep.append(j);
        }
        if (m_bondEditor)
            m_bondEditor->setAtoms(m_trajectoryAtoms[m_currentFrame]);
        if (m_perfOpt)
            m_perfOpt->setAtomCount(m_trajectoryAtoms[m_currentFrame].size());
        syncSceneToController(m_currentFrame, /*resetCamera=*/false, /*fullRebuild=*/true, /*keepView=*/true);
        selectAtoms(keep, /*append=*/false);
        buildForceAdjacency();
        invalidateNciTopology();
        emit fragmentsChanged();
        refreshNciOverlay();
        computeCollisions();
        onStructureChanged();
        emit moleculeUpdated(m_trajectoryAtoms[m_currentFrame], getCurrentFrameBonds());
    } else if (target >= 0 && fragment) {
        // Dock preview disabled: compute the docking now (attachFragment).
        QVector3D approach;
        if (attach >= 0 && attach < atoms.size() && target < atoms.size())
            approach = atoms[attach].position - atoms[target].position;
        std::sort(carried.begin(), carried.end(), std::greater<int>());
        for (int idx : carried)
            removeAtomAt(idx);
        attachFragment(*fragment, target, approach);
    } else {
        // Free drop: the Xx attachment point does not survive outside a carry —
        // the open bonding site is tracked by the valence indicator instead.
        int xxGlobal = -1;
        for (int idx : carried)
            if (idx >= 0 && idx < atoms.size() && atoms[idx].element == QLatin1String("Xx"))
                xxGlobal = idx;
        if (xxGlobal >= 0) {
            removeAtomAt(xxGlobal);
            QVector<int> keep;
            for (int idx : carried) {
                if (idx == xxGlobal)
                    continue;
                keep.append(idx > xxGlobal ? idx - 1 : idx);
            }
            selectAtoms(keep, /*append=*/false);
            syncSceneToController(m_currentFrame, /*resetCamera=*/false, /*fullRebuild=*/true, /*keepView=*/true);
            buildForceAdjacency();
            invalidateNciTopology();
            emit fragmentsChanged();
            refreshNciOverlay();
        }
        computeCollisions();
        onStructureChanged();
        emit moleculeUpdated(m_trajectoryAtoms[m_currentFrame], getCurrentFrameBonds());
    }
    if (keepCarrying && fragment) {
        startFragmentCarry(*fragment);  // Shift held: pick up the next copy
        return;
    }
    updateBuildHint();
}

void MoleculeViewer::cancelFragmentCarry()
{
    if (!m_carryActive)
        return;
    clearBuildBondPreview();
    const QVector<int> carried = m_carryAtoms;
    m_carryActive = false;
    m_carryAtoms.clear();
    m_carryAttach = -1;
    m_carryFragment = nullptr;
    if (m_scene)
        m_scene->setHoverAtom(-1);
    selectAtoms(carried, /*append=*/false);
    deleteSelection();  // removes the carried atoms again (own undo snapshot)
    if (buildMode())
        updateBuildHint();
}

int MoleculeViewer::openValenceCount() const
{
    if (m_currentFrame < 0 || m_currentFrame >= m_trajectoryAtoms.size())
        return 0;
    const QVector<Atom>& atoms = m_trajectoryAtoms[m_currentFrame];
    const QVector<Bond> bonds = getCurrentFrameBonds();
    int open = 0;
    for (int i = 0; i < atoms.size(); ++i)
        if (elem::isElementSymbol(atoms[i].element))
            open += build::openValence(i, atoms, bonds);
    return open;
}

void MoleculeViewer::addHydrogens(const QVector<int>& targets)
{
    if (m_currentFrame < 0 || m_currentFrame >= m_trajectoryAtoms.size())
        return;
    if (!canEditStructure()) {
        qWarning() << "addHydrogens: structure edits need a single frame and no running simulation";
        return;
    }
    QVector<Atom> newH;
    QVector<Bond> newBonds;
    build::generateHydrogens(m_trajectoryAtoms[m_currentFrame], getCurrentFrameBonds(),
        targets, newH, newBonds);
    if (newH.isEmpty())
        return;
    emit editSnapshotRequested(tr("Before add hydrogens"));
    QVector<Atom>& atoms = m_trajectoryAtoms[m_currentFrame];
    atoms += newH;
    if (m_currentFrame >= m_trajectoryBonds.size())
        m_trajectoryBonds.resize(m_currentFrame + 1);
    m_trajectoryBonds[m_currentFrame] += newBonds;  // indices are already absolute

    if (m_bondEditor)
        m_bondEditor->setAtoms(atoms);
    if (m_perfOpt)
        m_perfOpt->setAtomCount(atoms.size());
    syncSceneToController(m_currentFrame, /*resetCamera=*/false, /*fullRebuild=*/true, /*keepView=*/true);
    buildForceAdjacency();
    invalidateNciTopology();
    emit fragmentsChanged();
    refreshNciOverlay();
    computeCollisions();
    onStructureChanged();
    emit moleculeUpdated(atoms, getCurrentFrameBonds());
}

void MoleculeViewer::buildBond(int a, int b, int newOrder)
{
    if (a == b || m_currentFrame < 0 || m_currentFrame >= m_trajectoryAtoms.size())
        return;
    if (m_currentFrame >= m_trajectoryBonds.size())
        m_trajectoryBonds.resize(m_currentFrame + 1);
    QVector<Bond>& bonds = m_trajectoryBonds[m_currentFrame];
    int found = -1;
    for (int i = 0; i < bonds.size(); ++i)
        if ((bonds[i].atom1 == a && bonds[i].atom2 == b)
            || (bonds[i].atom1 == b && bonds[i].atom2 == a)) {
            found = i;
            break;
        }
    requestBuildSnapshot();
    if (found < 0)
        bonds.append({ a, b, qBound(1, newOrder, 3) });
    else
        bonds[found].bondOrder = (bonds[found].bondOrder % 3) + 1;  // 1->2->3->1

    // Claude Generated 2026 - Keep hydrogens consistent: raising a bond order can
    // over-saturate an endpoint that was already H-saturated ("build ring, add H,
    // then aromatize") — such endpoints give up one bonded H per excess valence.
    QVector<Atom>& atoms = m_trajectoryAtoms[m_currentFrame];
    QVector<int> doomed = build::excessHydrogens(a, atoms, bonds);
    for (int h : build::excessHydrogens(b, atoms, bonds))
        if (!doomed.contains(h))
            doomed.append(h);
    doomed.removeAll(a);  // never remove the two atoms just bonded
    doomed.removeAll(b);
    if (!doomed.isEmpty()) {
        std::sort(doomed.begin(), doomed.end(), std::greater<int>());
        for (int h : doomed) {
            atoms.remove(h);
            for (int i = bonds.size() - 1; i >= 0; --i) {
                if (bonds[i].atom1 == h || bonds[i].atom2 == h) {
                    bonds.remove(i);
                    continue;
                }
                if (bonds[i].atom1 > h)
                    --bonds[i].atom1;
                if (bonds[i].atom2 > h)
                    --bonds[i].atom2;
            }
        }
        clearSelection();  // indices shifted
        if (m_bondEditor)
            m_bondEditor->setAtoms(atoms);
        if (m_perfOpt)
            m_perfOpt->setAtomCount(atoms.size());
        syncSceneToController(m_currentFrame, /*resetCamera=*/false, /*fullRebuild=*/true, /*keepView=*/true);
    } else {
        refreshVisualization();
    }
    buildForceAdjacency();
    invalidateNciTopology();
    emit fragmentsChanged();
    refreshNciOverlay();
    computeCollisions();
    onStructureChanged();
    emit moleculeUpdated(m_trajectoryAtoms[m_currentFrame], getCurrentFrameBonds());
}

QVector3D MoleculeViewer::selectionCentroidLocal() const
{
    QVector3D c;
    if (m_selectedAtoms.isEmpty() || m_currentFrame < 0 || m_currentFrame >= m_trajectoryAtoms.size())
        return c;
    const QVector<Atom>& atoms = m_trajectoryAtoms[m_currentFrame];
    int n = 0;
    for (int idx : m_selectedAtoms)
        if (idx >= 0 && idx < atoms.size()) {
            c += atoms[idx].position;
            ++n;
        }
    if (n > 0)
        c /= float(n);
    return c;
}

// Translate every selected atom by a model-local delta, redraw cheaply (no camera
// jump), and re-check collisions for live red feedback.
void MoleculeViewer::moveSelection(const QVector3D& modelDelta)
{
    if (m_selectedAtoms.isEmpty() || m_currentFrame < 0 || m_currentFrame >= m_trajectoryAtoms.size())
        return;
    QVector<Atom>& atoms = m_trajectoryAtoms[m_currentFrame];
    for (int idx : m_selectedAtoms)
        if (idx >= 0 && idx < atoms.size())
            atoms[idx].position += modelDelta;
    syncSceneToController(m_currentFrame, /*resetCamera=*/false, /*fullRebuild=*/false);
    computeCollisions();
}

// Claude Generated 2026 - Rigid placement of an atom set: rotate about its own
// centroid, then translate. One snapshot for the pair, because putting a guest
// into a cavity is one gesture and a half-placed pose in the undo stack would be
// a nuisance rather than a safety net.
bool MoleculeViewer::transformAtoms(const QVector<int>& indices, const QVector3D& translation,
    const QVector3D& rotationAxis, double rotationDegrees, QString* error)
{
    const auto fail = [error](const QString& message) {
        if (error)
            *error = message;
        return false;
    };

    if (m_simulationActive) {
        return fail(tr("not while a simulation is running: the viewer rebuilds the frame from "
                       "the worker's geometry, so the move would be overwritten at the next "
                       "frame. Pull on the atoms instead, or stop the run first."));
    }
    if (!canEditStructure())
        return fail(tr("only single-frame structures can be edited, not a trajectory"));
    if (m_currentFrame < 0 || m_currentFrame >= m_trajectoryAtoms.size())
        return fail(tr("no structure is loaded"));
    if (indices.isEmpty())
        return fail(tr("no atoms given"));

    QVector<Atom>& atoms = m_trajectoryAtoms[m_currentFrame];
    for (int index : indices) {
        if (index < 0 || index >= atoms.size()) {
            return fail(tr("atom index %1 is outside 0..%2").arg(index).arg(atoms.size() - 1));
        }
    }

    emit editSnapshotRequested(tr("Move %1 atom(s)").arg(indices.size()));

    const bool rotating = !qFuzzyIsNull(rotationDegrees) && !rotationAxis.isNull();
    QVector3D centroid;
    QQuaternion rotation;
    if (rotating) {
        for (int index : indices)
            centroid += atoms[index].position;
        centroid /= float(indices.size());
        rotation = QQuaternion::fromAxisAndAngle(rotationAxis.normalized(),
            float(rotationDegrees));
    }

    for (int index : indices) {
        QVector3D position = atoms[index].position;
        if (rotating)
            position = centroid + rotation.rotatedVector(position - centroid);
        atoms[index].position = position + translation;
    }

    // Positions only: no atom was added or removed, so the bond graph and the
    // instancing buffers stand and the cheap path suffices.
    syncSceneToController(m_currentFrame, /*resetCamera=*/false, /*fullRebuild=*/false);
    computeCollisions();
    onStructureChanged();
    emit moleculeUpdated(m_trajectoryAtoms[m_currentFrame], getCurrentFrameBonds());
    if (error)
        error->clear();
    return true;
}

// Claude Generated 2026 - Apply a single-atom edit coming from the atom table.
// Position-only changes use the cheap updatePositions path; an element change
// needs an atom rebuild (radius/colour), but keepView avoids any camera jump.
void MoleculeViewer::setAtomInCurrentFrame(int index, const QString& element, const QVector3D& position)
{
    if (m_currentFrame < 0 || m_currentFrame >= m_trajectoryAtoms.size())
        return;
    QVector<Atom>& atoms = m_trajectoryAtoms[m_currentFrame];
    if (index < 0 || index >= atoms.size())
        return;
    const bool elementChanged = (atoms[index].element != element);
    atoms[index].element = element;
    atoms[index].position = position;
    syncSceneToController(m_currentFrame, /*resetCamera=*/false,
        /*fullRebuild=*/elementChanged, /*keepView=*/true);
    computeCollisions();
    onStructureChanged();
    emit moleculeUpdated(m_trajectoryAtoms[m_currentFrame], getCurrentFrameBonds());
}

// Claude Generated 2026 - Replace the whole current-frame geometry from parsed
// atoms (structure text-editor "Apply"). Single-frame only — editing a frame of a
// trajectory would desync the other frames. Re-detects bonds; keepView preserves
// the camera so an Apply does not jump the view.
bool MoleculeViewer::applyStructureFromAtoms(const QVector<Atom>& atoms)
{
    if (!canEditStructure() || atoms.isEmpty())
        return false;
    emit editSnapshotRequested(tr("Before apply structure text"));  // Claude Generated 2026
    if (m_trajectoryAtoms.isEmpty()) {
        m_trajectoryAtoms.resize(1);
        m_trajectoryBonds.resize(1);
        m_frameCount = 1;
        m_currentFrame = 0;
    }
    m_selectedAtoms.clear();  // indices may no longer be valid after a count change
    m_trajectoryAtoms[m_currentFrame] = atoms;
    m_trajectoryBonds[m_currentFrame] = detectBonds(atoms);
    syncSceneToController(m_currentFrame, /*resetCamera=*/false,
        /*fullRebuild=*/true, /*keepView=*/true);
    buildForceAdjacency();
    computeCollisions();
    onStructureChanged();
    emit moleculeUpdated(m_trajectoryAtoms[m_currentFrame], getCurrentFrameBonds());
    return true;
}

// Flag atoms that overlap (centre distance < kClashFactor * (vdw_i + vdw_j)). Bonded
// pairs and pairs entirely inside the moving selection (a rigid body) never clash.
void MoleculeViewer::computeCollisions()
{
    m_collisionAtoms.clear();
    if (m_currentFrame >= 0 && m_currentFrame < m_trajectoryAtoms.size()) {
        const QVector<Atom>& atoms = m_trajectoryAtoms[m_currentFrame];
        QSet<quint64> bonded;
        if (m_currentFrame < m_trajectoryBonds.size())
            for (const Bond& b : m_trajectoryBonds[m_currentFrame])
                bonded.insert(bondPairKey(b.atom1, b.atom2));
        const QSet<int> sel(m_selectedAtoms.begin(), m_selectedAtoms.end());
        QSet<int> clash;
        for (int i = 0; i < atoms.size(); ++i) {
            for (int j = i + 1; j < atoms.size(); ++j) {
                if (sel.contains(i) && sel.contains(j))
                    continue;  // rigid body: intra-selection never self-clashes
                if (bonded.contains(bondPairKey(i, j)))
                    continue;
                const float thr = (elem::vdwRadius(atoms[i].element)
                                   + elem::vdwRadius(atoms[j].element)) * kClashFactor;
                if ((atoms[i].position - atoms[j].position).length() < thr) {
                    clash.insert(i);
                    clash.insert(j);
                }
            }
        }
        m_collisionAtoms = QVector<int>(clash.begin(), clash.end());
    }
    if (m_scene)
        m_scene->setCollisionAtoms(m_collisionAtoms);
    emit collisionCountChanged(m_collisionAtoms.size());
}

// Re-detect connectivity after a move/edit so moved atoms gain/lose bonds, then
// recompute clashes and notify consumers. Keeps the camera fixed.
void MoleculeViewer::finalizeEdit()
{
    if (m_currentFrame < 0 || m_currentFrame >= m_trajectoryAtoms.size())
        return;
    if (m_currentFrame < m_trajectoryBonds.size()) {
        const QVector<Bond> newBonds = detectBondsHysteresis(
            m_trajectoryAtoms[m_currentFrame], m_trajectoryBonds[m_currentFrame]);
        if (!bondSetEqual(newBonds, m_trajectoryBonds[m_currentFrame])) {
            m_trajectoryBonds[m_currentFrame] = newBonds;
            if (m_scene) {
                QVector<SceneController::BondDatum> sb;
                sb.reserve(newBonds.size());
                for (const Bond& b : newBonds)
                    sb.append({ b.atom1, b.atom2, b.bondOrder });
                m_scene->updateBonds(sb);  // bonds only, no bounds/camera change
            }
            buildForceAdjacency();
            invalidateNciTopology();
            emit fragmentsChanged();
            refreshNciOverlay();  // the 1-2/1-3 exclusion set just changed
        }
    }
    computeCollisions();
    onStructureChanged();
    emit moleculeUpdated(m_trajectoryAtoms[m_currentFrame], getCurrentFrameBonds());
}

// Iteratively translate the moving selection (rigidly) along the net push-apart
// direction until no atom clashes with the rest, or a step cap is reached.
void MoleculeViewer::resolveClashes()
{
    if (m_selectedAtoms.isEmpty() || m_currentFrame < 0 || m_currentFrame >= m_trajectoryAtoms.size())
        return;
    emit editSnapshotRequested(tr("Before resolve clashes"));  // Claude Generated 2026
    const QSet<int> sel(m_selectedAtoms.begin(), m_selectedAtoms.end());
    QSet<quint64> bonded;
    if (m_currentFrame < m_trajectoryBonds.size())
        for (const Bond& b : m_trajectoryBonds[m_currentFrame])
            bonded.insert(bondPairKey(b.atom1, b.atom2));

    QVector<Atom>& atoms = m_trajectoryAtoms[m_currentFrame];
    constexpr int kMaxIter = 200;
    constexpr float kStep = 0.15f;  // Angstrom per iteration
    for (int iter = 0; iter < kMaxIter; ++iter) {
        QVector3D push;
        int clashes = 0;
        for (int s : sel) {
            if (s < 0 || s >= atoms.size())
                continue;
            for (int j = 0; j < atoms.size(); ++j) {
                if (sel.contains(j) || bonded.contains(bondPairKey(s, j)))
                    continue;
                const float thr = (elem::vdwRadius(atoms[s].element)
                                   + elem::vdwRadius(atoms[j].element)) * kClashFactor;
                QVector3D d = atoms[s].position - atoms[j].position;
                const float dist = d.length();
                if (dist < thr) {
                    ++clashes;
                    const QVector3D dir = (dist > 1e-4f) ? d / dist : QVector3D(1, 0, 0);
                    push += dir * (thr - dist);  // overlap-weighted
                }
            }
        }
        if (clashes == 0)
            break;
        if (push.lengthSquared() < 1e-8f)
            push = QVector3D(1, 0, 0);  // degenerate (fully enclosed): escape arbitrarily
        push.normalize();
        for (int s : sel)
            if (s >= 0 && s < atoms.size())
                atoms[s].position += push * kStep;
    }
    syncSceneToController(m_currentFrame, /*resetCamera=*/false, /*fullRebuild=*/false);
    finalizeEdit();
}

// Copy the selection (atoms + bonds internal to it) into the clipboard, re-indexed
// to a 0-based block.
void MoleculeViewer::copySelection()
{
    m_clipboardAtoms.clear();
    m_clipboardBonds.clear();
    if (m_selectedAtoms.isEmpty() || m_currentFrame < 0 || m_currentFrame >= m_trajectoryAtoms.size())
        return;
    const QVector<Atom>& atoms = m_trajectoryAtoms[m_currentFrame];
    QHash<int, int> remap;  // old index -> clipboard index
    for (int idx : m_selectedAtoms) {
        if (idx < 0 || idx >= atoms.size())
            continue;
        remap.insert(idx, m_clipboardAtoms.size());
        m_clipboardAtoms.append(atoms[idx]);
    }
    if (m_currentFrame < m_trajectoryBonds.size())
        for (const Bond& b : m_trajectoryBonds[m_currentFrame])
            if (remap.contains(b.atom1) && remap.contains(b.atom2))
                m_clipboardBonds.append({ remap[b.atom1], remap[b.atom2], b.bondOrder });
}

// Paste the clipboard into the current frame (small offset so it's visible), select
// it, and start placement. Single-frame only.
void MoleculeViewer::pasteClipboard()
{
    if (m_clipboardAtoms.isEmpty() || !canEditStructure())
        return;
    QVector<Atom> add = m_clipboardAtoms;
    const QVector3D offset(1.5f, 1.5f, 0.0f);
    for (Atom& a : add)
        a.position += offset;
    appendMolecule(add, m_clipboardBonds);
}

// Remove the selected atoms and their incident bonds, reindexing the survivors.
// Single-frame only.
void MoleculeViewer::deleteSelection()
{
    if (m_selectedAtoms.isEmpty() || !canEditStructure())
        return;
    if (m_currentFrame < 0 || m_currentFrame >= m_trajectoryAtoms.size())
        return;
    emit editSnapshotRequested(tr("Before delete"));  // pre-delete state for undo
    const QSet<int> del(m_selectedAtoms.begin(), m_selectedAtoms.end());
    const QVector<Atom>& atoms = m_trajectoryAtoms[m_currentFrame];
    QVector<Atom> kept;
    QVector<int> newIndex(atoms.size(), -1);  // old -> new (or -1 if deleted)
    for (int i = 0; i < atoms.size(); ++i) {
        if (del.contains(i))
            continue;
        newIndex[i] = kept.size();
        kept.append(atoms[i]);
    }
    QVector<Bond> keptBonds;
    if (m_currentFrame < m_trajectoryBonds.size())
        for (const Bond& b : m_trajectoryBonds[m_currentFrame]) {
            if (del.contains(b.atom1) || del.contains(b.atom2))
                continue;
            keptBonds.append({ newIndex[b.atom1], newIndex[b.atom2], b.bondOrder });
        }
    m_trajectoryAtoms[m_currentFrame] = kept;
    if (m_currentFrame < m_trajectoryBonds.size())
        m_trajectoryBonds[m_currentFrame] = keptBonds;

    m_selectedAtoms.clear();
    m_collisionAtoms.clear();
    if (m_bondEditor)
        m_bondEditor->setAtoms(kept);
    if (m_perfOpt)
        m_perfOpt->setAtomCount(kept.size());
    syncSceneToController(m_currentFrame, /*resetCamera=*/false, /*fullRebuild=*/true, /*keepView=*/true);
    buildForceAdjacency();
    computeCollisions();
    onStructureChanged();
    emit moleculeUpdated(m_trajectoryAtoms[m_currentFrame], getCurrentFrameBonds());
}

// ---------------------------------------------------------------------------
// Atom data accessors
// ---------------------------------------------------------------------------
QVector<QVector3D> MoleculeViewer::getAtomPositions() const
{
    QVector<QVector3D> positions;
    if (m_currentFrame >= 0 && m_currentFrame < m_trajectoryAtoms.size())
        for (const Atom& atom : m_trajectoryAtoms[m_currentFrame])
            positions.append(atom.position);
    return positions;
}

QVector<QString> MoleculeViewer::getAtomElements() const
{
    QVector<QString> elements;
    if (m_currentFrame >= 0 && m_currentFrame < m_trajectoryAtoms.size())
        for (const Atom& atom : m_trajectoryAtoms[m_currentFrame])
            elements.append(atom.element);
    return elements;
}

QVector<float> MoleculeViewer::getAtomCharges() const
{
    QVector<float> charges;
    if (m_currentFrame >= 0 && m_currentFrame < m_trajectoryAtoms.size())
        for (const Atom& atom : m_trajectoryAtoms[m_currentFrame])
            charges.append(atom.charge);
    return charges;
}

QVector<MoleculeViewer::Atom> MoleculeViewer::getCurrentFrameAtoms() const
{
    if (m_currentFrame >= 0 && m_currentFrame < m_trajectoryAtoms.size())
        return m_trajectoryAtoms[m_currentFrame];
    return {};
}

// ---------------------------------------------------------------------------
// Element data + bond detection (logic preserved from the Qt3D version)
// ---------------------------------------------------------------------------
// Claude Generated 2026 - getAtomColor()/getAtomRadius() removed: dead legacy
// helpers superseded by SceneController::schemeColor()/atomDrawRadius(), which
// are what the renderer actually uses.
float MoleculeViewer::getCovalentRadius(const QString& element)
{
    return elem::covalentRadius(element);
}

QVector<MoleculeViewer::Bond> MoleculeViewer::detectBonds(const QVector<Atom>& atoms)
{
    constexpr float BOND_TOLERANCE = 1.25f;
    QVector<QVector3D> positions;
    QVector<float> radius;
    positions.reserve(atoms.size());
    radius.reserve(atoms.size());
    for (const Atom& a : atoms) {
        positions.append(a.position);
        radius.append(getCovalentRadius(a.element));
    }
    QVector<Bond> detectedBonds;
    for (const auto& p : bonddetect::pairsWithin(positions, radius, BOND_TOLERANCE, BOND_TOLERANCE, nullptr))
        detectedBonds.append({ p.first, p.second, 1 });
    return detectedBonds;
}

// Claude Generated 2026 - per-frame bond detection with hysteresis. A currently-bonded pair is
// kept until it stretches past the looser BREAK threshold; an unbonded pair only forms a bond
// within the tighter FORM threshold. The gap between the two suppresses on/off flicker for bonds
// that vibrate near the cutoff at finite temperature. Pair search by cell list (bonddetect.h):
// the all-pairs loop with a string lookup of the radius per pair cost 610 to 714 ms per frame
// at 7320 atoms, on the GUI thread.
QVector<MoleculeViewer::Bond> MoleculeViewer::detectBondsHysteresis(
    const QVector<Atom>& atoms, const QVector<Bond>& previous)
{
    QSet<quint64> bonded;
    bonded.reserve(previous.size());
    for (const Bond& b : previous)
        bonded.insert(bondPairKey(b.atom1, b.atom2));

    QVector<QVector3D> positions;
    QVector<float> radius;
    positions.reserve(atoms.size());
    radius.reserve(atoms.size());
    for (const Atom& a : atoms) {
        positions.append(a.position);
        radius.append(getCovalentRadius(a.element));
    }

    constexpr float FORM = 1.25f;   // matches detectBonds() used at load
    constexpr float BREAK = 1.45f;  // ~16% looser before an existing bond is dropped
    QVector<Bond> result;
    for (const auto& p : bonddetect::pairsWithin(positions, radius, FORM, BREAK, &bonded))
        result.append({ p.first, p.second, 1 });
    return result;
}

// ---------------------------------------------------------------------------
// Screenshot
// ---------------------------------------------------------------------------
// Claude Generated 2026 - Reproducible view presets (camera + display).
ViewPreset MoleculeViewer::currentViewPreset(ZoomMode zoomMode) const
{
    ViewPreset p;
    p.zoomMode = zoomMode;
    if (m_scene) {
        p.rootRotation = m_scene->rootRotation();
        p.pan = m_scene->pan();
        p.cameraDistance = m_scene->cameraDistance();
        p.fieldOfView = m_scene->fieldOfView();
        p.sceneExtent = m_scene->sceneExtent();
        const float extent = qMax(p.sceneExtent, 1e-3f);
        p.zoomFactor = p.cameraDistance / extent;
    }

    return p;
}

// Claude Generated 2026 - A view is camera only (UX stage 3); the look is separate.
void MoleculeViewer::applyViewPreset(const ViewPreset& preset)
{
    if (m_scene) {
        float distance = preset.cameraDistance;
        if (preset.zoomMode == ZoomMode::Relative) {
            const float extent = qMax(m_scene->sceneExtent(), 1e-3f);
            distance = preset.zoomFactor * extent;
        }
        // Keep m_modelRotation in sync so mouse rotation continues from the
        // preset instead of snapping back to the pre-preset orientation.
        m_modelRotation = preset.rootRotation.normalized();
        if (distance > 0.0f)
            m_scene->setCameraTransform(preset.rootRotation, preset.pan, distance);
        else
            m_scene->resetView(); // no usable zoom -> frame molecule cleanly
        if (m_quickWindow)
            m_quickWindow->update();
    }
    emit viewPresetApplied();
}

// Claude Generated 2026 - The current appearance as a Look (look.h).
Look MoleculeViewer::currentLook() const
{
    Look l;
    l.colorScheme = static_cast<int>(m_colorScheme);
    l.atomTransparency = m_atomTransparency;
    l.atomShininess = m_atomShininess;
    l.fogEnabled = m_fogEnabled;
    l.fogIntensity = m_fogIntensity;
    l.fogDistance = m_fogDistance;
    l.ssaoEnabled = m_ssaoEnabled;
    l.ssaoIntensity = m_ssaoIntensity;
    l.ssaoRadius = m_ssaoRadius;
    l.ssaoBias = m_ssaoBias;
    l.bloomEnabled = m_bloomEnabled;
    l.bloomThreshold = m_bloomThreshold;
    l.bloomIntensity = m_bloomIntensity;
    l.hdrEnabled = m_hdrEnabled;
    l.exposure = m_exposure;
    for (int i = 0; i < 4; ++i)
        l.cornerLights[i] = m_cornerLightEnabled[i];
    l.background = m_backgroundColor;
    return l;
}

// Claude Generated 2026 - Apply a look. Only the look's own fields are set, so the
// quick toggles (NCI, hydrogen display, hidden molecules, labels, render style) and
// everything structure-specific keep their live values by construction.
void MoleculeViewer::applyLook(const Look& look)
{
    setColorScheme(static_cast<ColorScheme>(look.colorScheme));
    setAtomTransparency(look.atomTransparency);
    setAtomShininess(look.atomShininess);
    setFogEnabled(look.fogEnabled);
    setFogIntensity(look.fogIntensity);
    setFogDistance(look.fogDistance);
    setSSAOEnabled(look.ssaoEnabled);
    setSSAOIntensity(look.ssaoIntensity);
    setSSAORadius(look.ssaoRadius);
    setSSAOBias(look.ssaoBias);
    setBloomEnabled(look.bloomEnabled);
    setBloomThreshold(look.bloomThreshold);
    setBloomIntensity(look.bloomIntensity);
    setHDREnabled(look.hdrEnabled);
    setExposure(look.exposure);
    for (int i = 0; i < 4; ++i)
        setCornerLightEnabled(i, look.cornerLights[i]);
    setBackgroundColor(look.background);
    applyAppearanceToController();
    emit lookApplied(look.name);
}

// Claude Generated 2026 - The viewer's complete live display state. Single source
// of truth: UI panels sync from this struct, persistence saves it verbatim.
DisplaySettings MoleculeViewer::currentDisplaySettings() const
{
    DisplaySettings s;
    s.renderingMode = static_cast<int>(m_renderingMode);
    s.colorScheme = static_cast<int>(m_colorScheme);
    s.atomTransparency = m_atomTransparency;
    s.atomShininess = m_atomShininess;
    s.atomScaleFactor = m_atomScaleFactor;
    s.bondThickness = m_bondThickness;
    s.fogEnabled = m_fogEnabled;
    s.fogIntensity = m_fogIntensity;
    s.ssaoEnabled = m_ssaoEnabled;
    s.ssaoIntensity = m_ssaoIntensity;
    s.ssaoRadius = m_ssaoRadius;
    s.ssaoBias = m_ssaoBias;
    s.bloomEnabled = m_bloomEnabled;
    s.bloomThreshold = m_bloomThreshold;
    s.bloomIntensity = m_bloomIntensity;
    s.hdrEnabled = m_hdrEnabled;
    s.exposure = m_exposure;
    s.rotationMode = static_cast<int>(m_rotationMode);
    s.wallVisible = m_wallVisibleOverride;
    s.wallOpacity = getWallOpacity();
    s.nciSource = m_nciSource;
    s.nciHydrogenBonds = m_nciOptions.hydrogenBonds;
    s.nciHalogenBonds = m_nciOptions.halogenBonds;
    s.nciPiStacking = m_nciOptions.piStacking;
    s.nciCloseContacts = m_nciOptions.closeContacts;
    s.nciElectrostatics = m_nciOptions.electrostatics;
    s.nciDispersion = m_nciOptions.dispersion;
    s.nciHbDistance = m_nciOptions.hbMaxDistance;
    s.nciHbAngle = m_nciOptions.hbMinAngle;
    s.nciLabels = m_nciLabelsVisible;
    s.nciLiveMd = m_nciLiveMd;
    s.fragmentTint = m_fragmentTint;
    s.fragmentTintStrength = m_fragmentTintStrength;
    s.fragmentScale = m_fragmentScale;
    s.buildDockPreview = m_dockPreviewEnabled;
    s.hydrogenDisplay = static_cast<int>(m_hydrogenDisplay);
    s.fogDistance = m_fogDistance;
    s.backgroundColor = m_backgroundColor;
    for (int i = 0; i < 4; ++i)
        s.cornerLightEnabled[i] = m_cornerLightEnabled[i];
    return s;
}

// Claude Generated 2026 - Apply a full display-state struct (startup, Reset,
// presets). Counterpart of currentDisplaySettings(); the field-by-field setter
// lists that used to live in applyViewPreset() and DisplayPanel are gone.
void MoleculeViewer::applyDisplaySettings(const DisplaySettings& s, bool allowComputedNciSource)
{
    setRenderingMode(static_cast<RenderingMode>(s.renderingMode));
    setColorScheme(static_cast<ColorScheme>(s.colorScheme));
    setAtomTransparency(s.atomTransparency);
    setAtomShininess(s.atomShininess);
    setAtomScaleFactor(s.atomScaleFactor);
    setBondThickness(s.bondThickness);
    setFogEnabled(s.fogEnabled);
    setFogIntensity(s.fogIntensity);
    setSSAOEnabled(s.ssaoEnabled);
    setSSAOIntensity(s.ssaoIntensity);
    setSSAORadius(s.ssaoRadius);
    setSSAOBias(s.ssaoBias);
    setBloomEnabled(s.bloomEnabled);
    setBloomThreshold(s.bloomThreshold);
    setBloomIntensity(s.bloomIntensity);
    setHDREnabled(s.hdrEnabled);
    setExposure(s.exposure);
    setRotationMode(s.rotationMode);
    setWallVisibleOverride(s.wallVisible);
    setWallOpacity(s.wallOpacity);
    {
        nci::Options o = m_nciOptions;
        o.hydrogenBonds = s.nciHydrogenBonds;
        o.halogenBonds = s.nciHalogenBonds;
        o.piStacking = s.nciPiStacking;
        o.closeContacts = s.nciCloseContacts;
        o.electrostatics = s.nciElectrostatics;
        o.dispersion = s.nciDispersion;
        o.hbMaxDistance = s.nciHbDistance;
        o.hbMinAngle = s.nciHbAngle;
        m_nciOptions = o;
    }
    setFragmentTint(s.fragmentTint, s.fragmentTintStrength);
    setFragmentScale(s.fragmentScale);
    m_dockPreviewEnabled = s.buildDockPreview;
    if (s.hydrogenDisplay >= 0 && s.hydrogenDisplay <= 2)
        setHydrogenDisplay(static_cast<HydrogenDisplay>(s.hydrogenDisplay));
    setFogDistance(s.fogDistance);
    if (s.backgroundColor.isValid())
        setBackgroundColor(s.backgroundColor);
    for (int i = 0; i < 4; ++i)
        setCornerLightEnabled(i, s.cornerLightEnabled[i]);
    setNciLabelsVisible(s.nciLabels);
    m_nciLiveMd = s.nciLiveMd;
    // Calculated sources (>= 2) only make sense when analysis results follow.
    const int source = (s.nciSource <= 1 || allowComputedNciSource) ? s.nciSource : 0;
    setNciSource(source);
    refreshNciOverlay();  // setNciSource() no-ops when the source is unchanged

    applyAppearanceToController();

    emit renderingModeChanged(m_renderingMode);
    emit colorSchemeChanged(m_colorScheme);
    emit nciOptionsChanged(m_nciOptions);  // m_nciOptions was set directly above
}

void MoleculeViewer::setCameraOrientation(const QQuaternion& rotation)
{
    if (!m_scene)
        return;
    // Keep m_modelRotation in sync so mouse rotation continues from this
    // orientation instead of snapping back to the previous one.
    m_modelRotation = rotation.normalized();
    m_scene->setRootRotationOnly(rotation);
    if (m_quickWindow)
        m_quickWindow->update();
}

void MoleculeViewer::saveScreenshot(const QString& filename, int scaleFactor)
{
    if (!m_quickWindow) {
        qWarning() << "Cannot save screenshot: view not initialized";
        return;
    }
    // QQuickWidget renders through a render control: grab its framebuffer. The
    // native route is a real window and grabs itself.
    QImage shot = m_quickWidget ? m_quickWidget->grabFramebuffer() : m_quickWindow->grabWindow();
    if (scaleFactor > 1)
        shot = shot.scaled(shot.size() * scaleFactor, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    if (!shot.save(filename))
        qWarning() << "Failed to save screenshot to:" << filename;
}

void MoleculeViewer::saveScreenshotDialog()
{
    QString filter = tr("PNG Image (*.png);;JPEG Image (*.jpg *.jpeg);;All Files (*)");
    QString filename = QFileDialog::getSaveFileName(this, tr("Save Screenshot"), QString(), filter);
    if (filename.isEmpty())
        return;
    bool ok = false;
    int scaleFactor = QInputDialog::getInt(this, tr("Screenshot Resolution"),
        tr("Resolution multiplier (1x = current size):"), 1, 1, 4, 1, &ok);
    if (!ok)
        return;
    saveScreenshot(filename, scaleFactor);
    QMessageBox::information(this, tr("Screenshot Saved"), tr("Screenshot saved to:\n%1").arg(filename));
}

bool MoleculeViewer::exportImage(const QString& path, int width, int height, int background,
    bool ssaa, const ImageMetadata& metadata, const QColor& bgColor)
{
    if (!m_scene || width < 1 || height < 1)
        return false;

    // A separate SceneController (deep copy) — the QQuick3DInstancing nodes belong to a
    // single scene graph and cannot be shared with the live viewer.
    SceneController ctrl;
    ctrl.cloneStateFrom(m_scene);
    ctrl.setHighQualityAA(ssaa);
    const bool transparent = (background == 2);
    if (background == 1) {
        ctrl.setTransparentBackground(false);
        ctrl.setBackgroundColor(Qt::white);
    } else if (background == 3 && bgColor.isValid()) {
        ctrl.setTransparentBackground(false);
        ctrl.setBackgroundColor(bgColor);
    } else {
        ctrl.setTransparentBackground(transparent);
    }

    // Offscreen render via QQuickRenderControl + QRhi. grabWindow() on a hidden window
    // returns blank with the threaded render loop; the render control drives rendering
    // synchronously on this thread into a texture we read back.
    QQuickRenderControl renderControl;
    QQuickWindow quickWindow(&renderControl);
    quickWindow.setColor(transparent ? QColor(Qt::transparent) : ctrl.backgroundColor());
#if QT_CONFIG(vulkan) && __has_include(<vulkan/vulkan.h>)
    // Vulkan needs a QVulkanInstance. Prefer the live view's (native route) or the
    // top-level window's (QQuickWidget shares the widget backing-store RHI); only
    // create our own when neither carries one. Claude Generated 2026.
    if (QQuickWindow::graphicsApi() == QSGRendererInterface::Vulkan) {
        QVulkanInstance* inst = m_quickWindow ? m_quickWindow->vulkanInstance() : nullptr;
        if (!inst && window() && window()->windowHandle())
            inst = window()->windowHandle()->vulkanInstance();
        if (!inst) {
            // Kept alive for the process (a QVulkanInstance must outlive every
            // QQuickWindow that used it; destroying it at exit after QApplication
            // is gone is not safe either).
            static QVulkanInstance* s_exportInstance = nullptr;
            if (!s_exportInstance) {
                s_exportInstance = new QVulkanInstance;
                s_exportInstance->setExtensions(QQuickGraphicsConfiguration::preferredInstanceExtensions());
                if (!s_exportInstance->create()) {
                    qWarning() << "exportImage: QVulkanInstance::create() failed";
                    delete s_exportInstance;
                    s_exportInstance = nullptr;
                }
            }
            inst = s_exportInstance;
        }
        if (inst)
            quickWindow.setVulkanInstance(inst);
    }
#endif

    QQmlEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("controller"), &ctrl);
    QQmlComponent component(&engine, QUrl(QStringLiteral("qrc:/qml/src/qml/viewer3d.qml")));
    if (component.isError()) {
        for (const QQmlError& e : component.errors())
            qWarning() << "exportImage qml:" << e.toString();
        return false;
    }
    // Claude Generated 2026 - QScopedPointer so every early return below releases the
    // QML scene automatically (was 6 hand-written `delete rootObj`, one per exit path).
    QScopedPointer<QObject> root(component.create(engine.rootContext()));
    auto* rootItem = qobject_cast<QQuickItem*>(root.data());
    if (!rootItem)
        return false;
    rootItem->setParentItem(quickWindow.contentItem());
    rootItem->setSize(QSizeF(width, height));
    quickWindow.setGeometry(0, 0, width, height);

    if (!renderControl.initialize()) {
        qWarning() << "exportImage: QQuickRenderControl::initialize() failed";
        return false;
    }
    QRhi* rhi = renderControl.rhi();
    if (!rhi)
        return false;

    const QSize pixelSize(width, height);
    QScopedPointer<QRhiTexture> tex(rhi->newTexture(QRhiTexture::RGBA8, pixelSize, 1,
        QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource));
    QScopedPointer<QRhiRenderBuffer> ds(
        rhi->newRenderBuffer(QRhiRenderBuffer::DepthStencil, pixelSize, 1));
    if (!tex->create() || !ds->create())
        return false;
    QRhiTextureRenderTargetDescription rtDesc(QRhiColorAttachment(tex.data()));
    rtDesc.setDepthStencilBuffer(ds.data());
    QScopedPointer<QRhiTextureRenderTarget> rt(rhi->newTextureRenderTarget(rtDesc));
    QScopedPointer<QRhiRenderPassDescriptor> rp(rt->newCompatibleRenderPassDescriptor());
    rt->setRenderPassDescriptor(rp.data());
    if (!rt->create())
        return false;

    quickWindow.setRenderTarget(QQuickRenderTarget::fromRhiRenderTarget(rt.data()));

    renderControl.polishItems();
    renderControl.beginFrame();
    renderControl.sync();
    renderControl.render();

    QImage result;
    QRhiReadbackResult readback;
    readback.completed = [&result, &readback]() {
        const QImage img(reinterpret_cast<const uchar*>(readback.data.constData()),
            readback.pixelSize.width(), readback.pixelSize.height(),
            QImage::Format_RGBA8888_Premultiplied);
        result = img.copy();  // deep copy: readback.data is freed after the callback
    };
    QRhiResourceUpdateBatch* batch = rhi->nextResourceUpdateBatch();
    batch->readBackTexture(QRhiReadbackDescription(tex.data()), &readback);
    renderControl.commandBuffer()->resourceUpdate(batch);
    renderControl.endFrame();  // submits + runs the readback callback

    if (rhi->isYUpInFramebuffer()) {  // OpenGL is bottom-up
        // Claude Generated 2026 - QImage::flipped() is Qt 6.9+; CI pins 6.8.2, so
        // fall back to the (now-deprecated) mirrored() there. mirrored(false, true)
        // == flipped(Qt::Vertical).
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
        result = result.flipped(Qt::Vertical);
#else
        result = result.mirrored(false, true);
#endif
    }

    root.reset();              // release the QML scene before engine/ctrl go away
    renderControl.invalidate();

    if (result.isNull())
        return false;
    result = transparent ? result.convertToFormat(QImage::Format_ARGB32)
                         : result.convertToFormat(QImage::Format_RGB888);

    // Claude Generated 2026 - embed reproducibility/authorship as PNG text chunks.
    if (metadata.embed) {
        auto quat = metadata.cameraRotation;
        result.setText(QStringLiteral("Software"),
                       QStringLiteral("Qurcuma %1").arg(metadata.qurcumaVersion));
        result.setText(QStringLiteral("ExportTimestamp"), metadata.exportTimestamp);
        result.setText(QStringLiteral("ImageWidth"), QString::number(metadata.width));
        result.setText(QStringLiteral("ImageHeight"), QString::number(metadata.height));

        for (int i = 0; i < metadata.sourceFiles.size(); ++i) {
            const QString key = (i == 0) ? QStringLiteral("SourceFile")
                                          : QStringLiteral("SourceFile%1").arg(i + 1);
            result.setText(key, metadata.sourceFiles[i]);
        }

        result.setText(QStringLiteral("CameraRotation"),
                       QStringLiteral("%1,%2,%3,%4").arg(quat.scalar()).arg(quat.x()).arg(quat.y()).arg(quat.z()));
        result.setText(QStringLiteral("CameraDistance"), QString::number(metadata.cameraDistance));
        result.setText(QStringLiteral("CameraPan"),
                       QStringLiteral("%1,%2,%3").arg(metadata.cameraPan.x()).arg(metadata.cameraPan.y()).arg(metadata.cameraPan.z()));
        result.setText(QStringLiteral("ZoomMode"),
                       metadata.zoomMode == ZoomMode::Relative ? QStringLiteral("Relative")
                                                               : QStringLiteral("Absolute"));
        result.setText(QStringLiteral("ZoomFactor"), QString::number(metadata.zoomFactor));

        result.setText(QStringLiteral("RenderingMode"), QString::number(metadata.renderingMode));
        result.setText(QStringLiteral("ColorScheme"), QString::number(metadata.colorScheme));
        result.setText(QStringLiteral("AtomScale"), QString::number(metadata.atomScaleFactor));
        result.setText(QStringLiteral("BondThickness"), QString::number(metadata.bondThickness));
        result.setText(QStringLiteral("AtomTransparency"), QString::number(metadata.atomTransparency));
        result.setText(QStringLiteral("BackgroundColor"),
                       QStringLiteral("%1,%2,%3,%4")
                           .arg(metadata.backgroundColor.red()).arg(metadata.backgroundColor.green())
                           .arg(metadata.backgroundColor.blue()).arg(metadata.backgroundColor.alpha()));
        if (!metadata.effects.isEmpty())
            result.setText(QStringLiteral("Effects"), metadata.effects);

        if (!metadata.authorName.isEmpty())
            result.setText(QStringLiteral("Author"), metadata.authorName);
        if (!metadata.authorOrcid.isEmpty())
            result.setText(QStringLiteral("AuthorORCID"), metadata.authorOrcid);
        if (!metadata.authorInstitution.isEmpty())
            result.setText(QStringLiteral("AuthorInstitution"), metadata.authorInstitution);
        if (!metadata.license.isEmpty())
            result.setText(QStringLiteral("License"), metadata.license);

        if (!metadata.viewPresetName.isEmpty())
            result.setText(QStringLiteral("ViewPreset"), metadata.viewPresetName);
        if (!metadata.lookName.isEmpty())
            result.setText(QStringLiteral("Look"), metadata.lookName);
    }

    return result.save(path);
}

void MoleculeViewer::exportImageDialog(const QString& startDir, Settings* settings)
{
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Export Image"));
    auto* form = new QFormLayout(&dlg);

    // Default to 2x the current viewport size (true hi-res, keeps the on-screen aspect).
    const QSize cur = m_container ? m_container->size() : QSize(1280, 960);
    auto* wSpin = new QSpinBox(&dlg);
    wSpin->setRange(64, 16384);
    wSpin->setValue(qMax(64, cur.width() * 2));
    wSpin->setSuffix(tr(" px"));
    auto* hSpin = new QSpinBox(&dlg);
    hSpin->setRange(64, 16384);
    hSpin->setValue(qMax(64, cur.height() * 2));
    hSpin->setSuffix(tr(" px"));
    form->addRow(tr("Width:"), wSpin);
    form->addRow(tr("Height:"), hSpin);

    auto* bgCombo = new QComboBox(&dlg);
    bgCombo->addItem(tr("Transparent"), 2);
    bgCombo->addItem(tr("White"), 1);
    bgCombo->addItem(tr("Scene background"), 0);
    form->addRow(tr("Background:"), bgCombo);

    auto* ssaaCheck = new QCheckBox(tr("High-quality antialiasing (SSAA)"), &dlg);
    ssaaCheck->setChecked(true);
    form->addRow(QString(), ssaaCheck);

    // Claude Generated 2026 - reproducibility metadata + optional view preset.
    auto* embedCheck = new QCheckBox(tr("Embed metadata (PNG)"), &dlg);
    embedCheck->setChecked(true);
    embedCheck->setToolTip(tr("Write source file, camera, display settings and operator "
                              "authorship as PNG text chunks. JPEG/TIFF get no metadata (Qt6 cannot write EXIF)."));
    form->addRow(QString(), embedCheck);

    // Claude Generated 2026 - Camera view and look are chosen separately (UX stage 3);
    // the names of both are stored in the image metadata.
    auto* presetCombo = new QComboBox(&dlg);
    presetCombo->addItem(tr("(current)"), QString());
    if (settings) {
        for (const ViewPreset& p : settings->viewPresets())
            presetCombo->addItem(p.name, p.name);
    }
    presetCombo->setToolTip(tr("Apply a saved camera view before exporting."));
    form->addRow(tr("View:"), presetCombo);

    QVector<Look> exportLooks = looks::builtIn();
    if (settings)
        exportLooks += settings->userLooks();
    auto* lookCombo = new QComboBox(&dlg);
    lookCombo->addItem(tr("(current)"), -1);
    for (int i = 0; i < exportLooks.size(); ++i)
        lookCombo->addItem(exportLooks[i].name, i);
    lookCombo->setToolTip(tr("Apply a look (colours, lighting, effects, background) before "
                             "exporting. It stays applied afterwards."));
    form->addRow(tr("Look:"), lookCombo);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dlg);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted)
        return;

    const int bg = bgCombo->currentData().toInt();
    // Apply an optional camera view and look before rendering so the figure matches them.
    QString presetName;
    if (settings) {
        const QString sel = presetCombo->currentData().toString();
        if (!sel.isEmpty()) {
            for (const ViewPreset& p : settings->viewPresets()) {
                if (p.name == sel) {
                    applyViewPreset(p);
                    presetName = sel;
                    break;
                }
            }
        }
    }
    QString lookName;
    const int lookIndex = lookCombo->currentData().toInt();
    if (lookIndex >= 0 && lookIndex < exportLooks.size()) {
        applyLook(exportLooks[lookIndex]);
        lookName = exportLooks[lookIndex].name;
    }

    // Build the metadata to embed.
    ImageMetadata meta;
    if (embedCheck->isChecked()) {
        meta = buildImageMetadata(settings, presetName);
        meta.lookName = lookName;  // Claude Generated 2026
    } else {
        meta.embed = false;
    }

    const QString filter = (bg == 2)
        ? tr("PNG Image (*.png)")  // alpha needs PNG
        : tr("PNG Image (*.png);;JPEG Image (*.jpg *.jpeg)");
    // Default to the current workspace directory (suggest a file name there).
    const QString defaultPath = startDir.isEmpty()
        ? QString()
        : QDir(startDir).filePath(QStringLiteral("molecule.png"));
    QString path = QFileDialog::getSaveFileName(this, tr("Export Image"), defaultPath, filter);
    if (path.isEmpty())
        return;
    if (!path.contains(QLatin1Char('.')))
        path += QStringLiteral(".png");

    meta.width = wSpin->value();
    meta.height = hSpin->value();

    QApplication::setOverrideCursor(Qt::WaitCursor);
    const bool ok = exportImage(path, wSpin->value(), hSpin->value(), bg, ssaaCheck->isChecked(), meta);
    QApplication::restoreOverrideCursor();
    if (ok) {
        emit imageExported(path);  // let the image-gallery dock pick it up
        QMessageBox::information(this, tr("Export Image"), tr("Image saved to:\n%1").arg(path));
    } else
        QMessageBox::warning(this, tr("Export Image"),
            tr("Failed to export the image (the offscreen render returned no content)."));
}

// Claude Generated 2026 - shared metadata assembly for both export paths so the
// dialog and the quick "Photo" export embed identical provenance.
ImageMetadata MoleculeViewer::buildImageMetadata(Settings* settings, const QString& presetName)
{
    ImageMetadata meta;
    meta.embed = true;
    if (settings) {
        meta.authorName = settings->operatorName();
        meta.authorOrcid = settings->operatorOrcid();
        meta.authorInstitution = settings->operatorInstitution();
        meta.license = settings->operatorLicense();
    }
    if (!m_currentFilePath.isEmpty())
        meta.sourceFiles << m_currentFilePath;

    const ViewPreset cam = currentViewPreset(ZoomMode::Absolute);
    meta.cameraRotation = cam.rootRotation;
    meta.cameraPan = cam.pan;
    meta.cameraDistance = cam.cameraDistance;
    meta.zoomMode = cam.zoomMode;
    meta.zoomFactor = cam.zoomFactor;

    meta.renderingMode = static_cast<int>(m_renderingMode);
    meta.colorScheme = static_cast<int>(m_colorScheme);
    meta.atomScaleFactor = m_atomScaleFactor;
    meta.bondThickness = m_bondThickness;
    meta.atomTransparency = m_atomTransparency;
    meta.backgroundColor = m_backgroundColor;
    meta.effects = QStringLiteral("SSAO=%1,Bloom=%2,HDR=%3,Fog=%4")
                       .arg(m_ssaoEnabled ? 1 : 0).arg(m_bloomEnabled ? 1 : 0)
                       .arg(m_hdrEnabled ? 1 : 0).arg(m_fogEnabled ? 1 : 0);

    meta.qurcumaVersion = QCoreApplication::applicationVersion();
    meta.exportTimestamp = QDateTime::currentDateTime().toString(Qt::ISODate);
    meta.viewPresetName = presetName;
    return meta;
}

// Claude Generated 2026 - dialog-free export triggered by the viewer-bar "Photo"
// button. Uses the dialog defaults (2× viewport, transparent, SSAA) and an
// auto-generated file name so a figure is one click away.
QString MoleculeViewer::quickExportImage(const QString& startDir, Settings* settings)
{
    if (!m_scene)
        return QString();

    const QSize cur = m_container ? m_container->size() : QSize(1280, 960);
    const int w = qMax(64, cur.width() * 2);
    const int h = qMax(64, cur.height() * 2);

    // Background from the viewer-bar Photo controls: transparent checkbox wins,
    // otherwise the colour preset (invalid = scene colour). See exportImage().
    int bgMode = 2;  // transparent
    QColor bgColor;
    if (!m_photoTransparent) {
        if (m_photoBgColor.isValid()) {
            bgMode = 3;
            bgColor = m_photoBgColor;
        } else {
            bgMode = 0;  // scene colour
        }
    }

    const QString dir = startDir.isEmpty() ? QDir::homePath() : startDir;
    QString stem = QStringLiteral("qurcuma");
    if (!m_currentFilePath.isEmpty())
        stem = QFileInfo(m_currentFilePath).completeBaseName();
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    const QString path = QDir(dir).filePath(QStringLiteral("%1_%2.png").arg(stem, stamp));

    ImageMetadata meta = buildImageMetadata(settings, QString());
    meta.width = w;
    meta.height = h;

    QApplication::setOverrideCursor(Qt::WaitCursor);
    const bool ok = exportImage(path, w, h, bgMode, /*ssaa=*/true, meta, bgColor);
    QApplication::restoreOverrideCursor();
    if (!ok)
        return QString();
    emit imageExported(path);
    return path;
}

// ---------------------------------------------------------------------------
// Animation
// ---------------------------------------------------------------------------
void MoleculeViewer::startAnimation()
{
    if (m_trajectoryAtoms.size() <= 1) {
        qWarning() << "Cannot start animation: no trajectory data";
        return;
    }
    if (m_isAnimating)
        return;
    m_isAnimating = true;
    if (!m_animationTimer) {
        m_animationTimer = new QTimer(this);
        connect(m_animationTimer, &QTimer::timeout, this, &MoleculeViewer::onAnimationTick);
    }
    m_animationTimer->start(qMax(1, 1000 / m_animationFPS));
    emit animationStateChanged(true);
}

void MoleculeViewer::stopAnimation()
{
    if (m_animationTimer)
        m_animationTimer->stop();
    const bool wasAnimating = m_isAnimating;
    m_isAnimating = false;
    if (wasAnimating)
        emit animationStateChanged(false);
}

// Claude Generated 2026 - Focus gate for the playback keys (Space, arrows).
bool MoleculeViewer::viewportHasFocus() const
{
    return m_container && m_container->hasFocus();
}

// Claude Generated 2026 - Play/pause as one action (toggle button, Space).
void MoleculeViewer::toggleAnimation()
{
    if (m_isAnimating)
        stopAnimation();
    else
        startAnimation();
}

void MoleculeViewer::setAnimationFPS(int fps)
{
    m_animationFPS = qBound(1, fps, 60);
    if (m_isAnimating && m_animationTimer)
        m_animationTimer->setInterval(qMax(1, 1000 / m_animationFPS));
}

void MoleculeViewer::onAnimationTick()
{
    if (m_trajectoryAtoms.isEmpty()) {
        stopAnimation();
        return;
    }
    int next = m_currentFrame + 1;
    if (next >= m_trajectoryAtoms.size()) {
        if (m_animationLoop)
            next = 0;
        else {
            stopAnimation();
            return;
        }
    }
    updateFramePositions(next);
}

// ---------------------------------------------------------------------------
// Bond-edit auto-save
// ---------------------------------------------------------------------------
void MoleculeViewer::onStructureChanged()
{
    if (m_autoSaveEnabled && !m_currentFilePath.isEmpty()) {
        m_hasUnsavedChanges = true;
        m_autoSaveTimer->stop();
        m_autoSaveTimer->start();
    }
}

void MoleculeViewer::onAutoSaveTimer()
{
    if (!m_autoSaveEnabled || m_currentFilePath.isEmpty() || m_trajectoryAtoms.isEmpty())
        return;
    if (!m_hasUnsavedChanges)
        return;
    if (!QFile::exists(m_currentFilePath + ".backup"))
        QFile::copy(m_currentFilePath, m_currentFilePath + ".backup");

    XYZParser::XYZFrame xyzFrame;
    if (XYZParser::convertFromMoleculeViewer(m_trajectoryAtoms[m_currentFrame],
            QString("Auto-saved frame %1").arg(m_currentFrame + 1), xyzFrame)) {
        if (XYZParser::writeFile(m_currentFilePath, xyzFrame))
            m_hasUnsavedChanges = false;
        else
            qWarning() << "Auto-save failed for:" << m_currentFilePath;
    }
}

// ---------------------------------------------------------------------------
// Control panel (top bar) — preserved verbatim from the Qt3D version
// ---------------------------------------------------------------------------
QFrame* MoleculeViewer::createSeparator()
{
    QFrame* separator = new QFrame;
    separator->setFrameShape(QFrame::VLine);
    separator->setFrameShadow(QFrame::Sunken);
    separator->setMaximumWidth(2);
    return separator;
}

namespace {

// Claude Generated 2026 - Drawn icons for the viewer bar. Theme icons vary
// wildly between desktops (and were often missing entirely); these render
// crisp, consistent glyphs from the palette's text colour, so they fit both
// light and dark themes and every button actually has an icon.
QIcon barIcon(const QString& kind, const QColor& color)
{
    constexpr int size = 20;
    constexpr qreal dpr = 2.0;  // crisp on HiDPI
    QPixmap pm(int(size * dpr), int(size * dpr));
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QPen pen(color, 1.6);
    pen.setCapStyle(Qt::RoundCap);
    p.setPen(pen);

    if (kind == QLatin1String("measure")) {
        // Diagonal ruler with tick marks.
        p.drawLine(QPointF(4, 16), QPointF(16, 4));
        p.drawLine(QPointF(7, 13), QPointF(9, 15));
        p.drawLine(QPointF(10, 10), QPointF(12, 12));
        p.drawLine(QPointF(13, 7), QPointF(15, 9));
    } else if (kind == QLatin1String("edit")) {
        // Four-direction move cross.
        p.drawLine(QPointF(10, 4), QPointF(10, 16));
        p.drawLine(QPointF(4, 10), QPointF(16, 10));
        p.drawLine(QPointF(8, 6), QPointF(10, 4));
        p.drawLine(QPointF(12, 6), QPointF(10, 4));
        p.drawLine(QPointF(8, 14), QPointF(10, 16));
        p.drawLine(QPointF(12, 14), QPointF(10, 16));
        p.drawLine(QPointF(6, 8), QPointF(4, 10));
        p.drawLine(QPointF(6, 12), QPointF(4, 10));
        p.drawLine(QPointF(14, 8), QPointF(16, 10));
        p.drawLine(QPointF(14, 12), QPointF(16, 10));
    } else if (kind == QLatin1String("build")) {
        // Hexagon (ring) with a plus for the new atom.
        QPolygonF hex;
        for (int i = 0; i < 6; ++i) {
            const qreal a = qDegreesToRadians(60.0 * i - 90.0);
            hex << QPointF(9 + 5.5 * std::cos(a), 11 + 5.5 * std::sin(a));
        }
        p.drawPolygon(hex);
        p.drawLine(QPointF(16, 3), QPointF(16, 7));
        p.drawLine(QPointF(14, 5), QPointF(18, 5));
    } else if (kind == QLatin1String("nci")) {
        // Two atoms with a dashed contact between them.
        p.setBrush(color);
        p.drawEllipse(QPointF(4.5, 10), 2.2, 2.2);
        p.drawEllipse(QPointF(15.5, 10), 2.2, 2.2);
        p.setBrush(Qt::NoBrush);
        QPen dashed(color, 1.6, Qt::DashLine);
        dashed.setDashPattern({ 2.0, 2.0 });
        p.setPen(dashed);
        p.drawLine(QPointF(7.5, 10), QPointF(12.5, 10));
    } else if (kind == QLatin1String("photo")) {
        // Camera body, viewfinder bump and lens.
        p.drawRoundedRect(QRectF(3, 6.5, 14, 10), 2, 2);
        p.drawLine(QPointF(7.5, 6.5), QPointF(8.5, 4.5));
        p.drawLine(QPointF(8.5, 4.5), QPointF(11.5, 4.5));
        p.drawLine(QPointF(11.5, 4.5), QPointF(12.5, 6.5))
            ;
        p.drawEllipse(QPointF(10, 11.5), 3.2, 3.2);
    } else if (kind == QLatin1String("addh")) {
        // Circled H with a small plus.
        p.drawEllipse(QPointF(9, 11), 6, 6);
        QFont f = p.font();
        f.setBold(true);
        f.setPixelSize(8);
        p.setFont(f);
        p.drawText(QRectF(3, 5, 12, 12), Qt::AlignCenter, QStringLiteral("H"));
        p.drawLine(QPointF(16.5, 3), QPointF(16.5, 7));
        p.drawLine(QPointF(14.5, 5), QPointF(18.5, 5));
    } else if (kind == QLatin1String("clean")) {
        // Sparkle: one big and one small four-point star.
        p.drawLine(QPointF(8, 3.5), QPointF(8, 12.5));
        p.drawLine(QPointF(3.5, 8), QPointF(12.5, 8));
        p.drawLine(QPointF(5.5, 5.5), QPointF(10.5, 10.5));
        p.drawLine(QPointF(10.5, 5.5), QPointF(5.5, 10.5));
        p.drawLine(QPointF(15.5, 12), QPointF(15.5, 17));
        p.drawLine(QPointF(13, 14.5), QPointF(18, 14.5));
    } else if (kind == QLatin1String("new")) {
        // Blank page with a folded corner.
        p.drawLine(QPointF(5, 3), QPointF(12, 3));
        p.drawLine(QPointF(12, 3), QPointF(15, 6));
        p.drawLine(QPointF(15, 6), QPointF(15, 17));
        p.drawLine(QPointF(15, 17), QPointF(5, 17));
        p.drawLine(QPointF(5, 17), QPointF(5, 3));
        p.drawLine(QPointF(12, 3), QPointF(12, 6));
        p.drawLine(QPointF(12, 6), QPointF(15, 6));
    } else if (kind == QLatin1String("gear")) {
        // Gear: ring with radial teeth.
        p.drawEllipse(QPointF(10, 10), 4, 4);
        for (int i = 0; i < 8; ++i) {
            const qreal a = qDegreesToRadians(45.0 * i);
            p.drawLine(QPointF(10 + 5 * std::cos(a), 10 + 5 * std::sin(a)),
                QPointF(10 + 7 * std::cos(a), 10 + 7 * std::sin(a)));
        }
    } else if (kind == QLatin1String("view")) {
        // Claude Generated 2026 - Plain viewing: a mouse pointer.
        p.setBrush(color);
        p.drawPolygon(QPolygonF({ QPointF(6, 3), QPointF(6, 15), QPointF(9, 12),
            QPointF(11.5, 17), QPointF(13.5, 16), QPointF(11, 11), QPointF(15, 11) }));
    } else if (kind == QLatin1String("first") || kind == QLatin1String("last")
        || kind == QLatin1String("prev") || kind == QLatin1String("next")
        || kind == QLatin1String("play")) {
        // Claude Generated 2026 - Frame navigation: filled triangle, bar for first/last.
        const bool left = (kind == QLatin1String("first") || kind == QLatin1String("prev"));
        p.setBrush(color);
        if (left)
            p.drawPolygon(QPolygonF({ QPointF(14, 4), QPointF(14, 16), QPointF(6, 10) }));
        else
            p.drawPolygon(QPolygonF({ QPointF(6, 4), QPointF(6, 16), QPointF(14, 10) }));
        if (kind == QLatin1String("first"))
            p.drawLine(QPointF(5, 4), QPointF(5, 16));
        if (kind == QLatin1String("last"))
            p.drawLine(QPointF(15, 4), QPointF(15, 16));
    } else if (kind == QLatin1String("pause")) {
        p.setBrush(color);
        p.drawRect(QRectF(6, 4.5, 2.5, 11));
        p.drawRect(QRectF(11.5, 4.5, 2.5, 11));
    } else if (kind == QLatin1String("hbond") || kind == QLatin1String("hydrogen")) {
        // Claude Generated 2026 - A bold H; for hydrogen bonds with a dashed contact.
        QFont f = p.font();
        f.setBold(true);
        f.setPixelSize(10);
        p.setFont(f);
        if (kind == QLatin1String("hbond")) {
            p.drawText(QRectF(1, 4, 10, 12), Qt::AlignCenter, QStringLiteral("H"));
            QPen dashed(color, 1.6, Qt::DashLine);
            dashed.setDashPattern({ 1.5, 1.5 });
            p.setPen(dashed);
            p.drawLine(QPointF(11, 10), QPointF(16, 10));
            p.setPen(pen);
            p.setBrush(color);
            p.drawEllipse(QPointF(17.5, 10), 1.8, 1.8);
        } else {
            p.drawEllipse(QPointF(10, 10), 7, 7);
            p.drawText(QRectF(4, 4, 12, 12), Qt::AlignCenter, QStringLiteral("H"));
        }
    } else if (kind == QLatin1String("molecules")) {
        // Claude Generated 2026 - Small molecules (solvent): two bent triatomics.
        const auto water = [&](qreal x, qreal y) {
            p.drawLine(QPointF(x, y), QPointF(x - 3, y + 3));
            p.drawLine(QPointF(x, y), QPointF(x + 3, y + 3));
            p.setBrush(color);
            p.drawEllipse(QPointF(x, y), 2, 2);
            p.setBrush(Qt::NoBrush);
        };
        water(6, 5);
        water(14, 11);
    } else if (kind == QLatin1String("style")) {
        // Claude Generated 2026 - Render style: ball and stick.
        p.drawLine(QPointF(7, 13), QPointF(13, 7));
        p.setBrush(color);
        p.drawEllipse(QPointF(6, 14), 3, 3);
        p.drawEllipse(QPointF(14, 6), 3, 3);
    } else if (kind == QLatin1String("look")) {
        // Claude Generated 2026 - Look (colours, lighting, effects): a half-lit sphere.
        p.drawEllipse(QPointF(10, 10), 7, 7);
        QPainterPath lit;
        lit.moveTo(10, 3);
        lit.arcTo(QRectF(3, 3, 14, 14), 90, 180);
        lit.closeSubpath();
        p.fillPath(lit, color);
    }
    return QIcon(pm);
}

} // namespace

// Claude Generated 2026 - Attach MainWindow's shared NCI source menu to the bar
// button's dropdown, so bar, View menu and palette use one action set.
void MoleculeViewer::setNciQuickMenu(QMenu* menu)
{
    if (m_nciButton)
        m_nciButton->setMenu(menu);
}

void MoleculeViewer::setupControlPanel()
{
    // Claude Generated 2026 - One palette-derived colour for all drawn bar icons.
    const QColor iconColor = palette().color(QPalette::ButtonText);
    m_controlPanel = new QWidget;
    m_controlPanel->setMaximumHeight(50);
    m_controlPanel->setAutoFillBackground(true);
    QPalette pal = m_controlPanel->palette();
    pal.setColor(QPalette::Window, pal.color(QPalette::Base).lighter(105));
    m_controlPanel->setPalette(pal);
    m_controlPanel->setStyleSheet("QWidget { border-bottom: 1px solid palette(mid); }");

    QHBoxLayout* panelLayout = new QHBoxLayout(m_controlPanel);
    panelLayout->setContentsMargins(5, 3, 5, 3);
    panelLayout->setSpacing(5);

    // Frame navigation (hidden when frameCount == 1)
    m_frameControlWidget = new QWidget;
    QHBoxLayout* frameLayout = new QHBoxLayout(m_frameControlWidget);
    frameLayout->setContentsMargins(0, 0, 0, 0);
    frameLayout->setSpacing(3);

    // Claude Generated 2026 - first/prev/next/last; Left/Right and Ctrl+Left/Right
    // shortcuts are handled in MainWindow's app event filter. Drawn icons like the
    // rest of the bar (were Unicode glyphs on push buttons).
    auto addNavButton = [&](const QString& icon, const QString& tip, void (MoleculeViewer::*slot)()) {
        auto* b = new QToolButton;
        b->setIcon(barIcon(icon, iconColor));
        b->setToolTip(tip);
        b->setAutoRaise(true);
        connect(b, &QToolButton::clicked, this, slot);
        frameLayout->addWidget(b);
    };
    addNavButton(QStringLiteral("first"), tr("First Frame (Ctrl+Left)"), &MoleculeViewer::firstFrame);
    addNavButton(QStringLiteral("prev"), tr("Previous Frame (Left)"), &MoleculeViewer::previousFrame);
    addNavButton(QStringLiteral("next"), tr("Next Frame (Right)"), &MoleculeViewer::nextFrame);
    addNavButton(QStringLiteral("last"), tr("Last Frame (Ctrl+Right)"), &MoleculeViewer::lastFrame);

    m_frameSlider = new QSlider(Qt::Horizontal);
    m_frameSlider->setMinimum(0);
    m_frameSlider->setMaximum(0);
    m_frameSlider->setToolTip(tr("Navigate through trajectory frames"));
    connect(m_frameSlider, &QSlider::valueChanged, this, &MoleculeViewer::showFrame);
    frameLayout->addWidget(m_frameSlider, 1);

    m_frameLabel = new QLabel("0/0");
    m_frameLabel->setMinimumWidth(50);
    m_frameLabel->setAlignment(Qt::AlignCenter);
    frameLayout->addWidget(m_frameLabel);

    // Claude Generated 2026 - Counts from 1 like the "n/N" label next to it. Jumping calls
    // showFrame(), which updates slider and box itself with their signals blocked (the old
    // handler only moved the slider with signals blocked, so the frame never changed).
    m_frameJumpBox = new QSpinBox;
    m_frameJumpBox->setMinimum(1);
    m_frameJumpBox->setMaximum(1);
    m_frameJumpBox->setMaximumWidth(60);
    m_frameJumpBox->setToolTip(tr("Jump to frame number"));
    connect(m_frameJumpBox, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int value) {
        if (value - 1 != m_currentFrame)
            showFrame(value - 1);
    });
    frameLayout->addWidget(m_frameJumpBox);
    // The separator lives inside the group, so it hides with it for single structures.
    frameLayout->addWidget(createSeparator());

    m_frameControlWidget->setVisible(false);
    panelLayout->addWidget(m_frameControlWidget, 1);

    // Playback — only shown for multi-frame files (hidden for a single structure).
    m_playbackWidget = new QWidget;
    QHBoxLayout* playbackLayout = new QHBoxLayout(m_playbackWidget);
    playbackLayout->setContentsMargins(0, 0, 0, 0);
    playbackLayout->setSpacing(3);

    // Claude Generated 2026 - One play/pause toggle whose icon shows the state
    // (was two separate buttons with no running indication). Space toggles too.
    auto* playButton = new QToolButton;
    playButton->setIcon(barIcon(QStringLiteral("play"), iconColor));
    playButton->setToolTip(tr("Play/Pause Animation (Space)"));
    playButton->setAutoRaise(true);
    connect(playButton, &QToolButton::clicked, this, &MoleculeViewer::toggleAnimation);
    connect(this, &MoleculeViewer::animationStateChanged, playButton, [playButton, iconColor](bool running) {
        playButton->setIcon(barIcon(running ? QStringLiteral("pause") : QStringLiteral("play"), iconColor));
    });
    playbackLayout->addWidget(playButton);

    QSpinBox* fpsSpinBox = new QSpinBox;
    fpsSpinBox->setRange(1, 60);
    fpsSpinBox->setValue(m_animationFPS);
    fpsSpinBox->setMaximumWidth(50);
    fpsSpinBox->setSuffix(" fps");
    connect(fpsSpinBox, QOverload<int>::of(&QSpinBox::valueChanged), [this](int value) {
        setAnimationFPS(value);
    });
    playbackLayout->addWidget(fpsSpinBox);

    QCheckBox* loopCheckbox = new QCheckBox(tr("Loop"));
    loopCheckbox->setChecked(true);
    connect(loopCheckbox, &QCheckBox::toggled, this, &MoleculeViewer::setAnimationLoop);
    playbackLayout->addWidget(loopCheckbox);
    playbackLayout->addWidget(createSeparator());

    m_playbackWidget->setVisible(false);
    panelLayout->addWidget(m_playbackWidget);

    // Claude Generated 2026 - Tool selector: one exclusive group View · Measure · Edit ·
    // Build over setInteractionMode(), mirrored from interactionModeChanged whatever
    // changed the mode (menu, key, Esc). Bond editing is a Build sub-tool in its dropdown.
    auto* toolGroup = new QButtonGroup(m_controlPanel);
    toolGroup->setExclusive(true);
    auto makeToolButton = [&](const QString& text, const QString& icon, const QString& tip) {
        auto* b = new QToolButton;
        b->setText(text);
        b->setCheckable(true);
        b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        b->setIcon(barIcon(icon, iconColor));
        b->setToolTip(tip);
        panelLayout->addWidget(b);
        return b;
    };
    QToolButton* viewBtn = makeToolButton(tr("View"), QStringLiteral("view"),
        tr("Plain viewing: drag rotates, click selects an atom, W A S D Q E rotate (W/S tilt, "
           "A/D turn, Q/E roll) while the 3D view has the focus. Esc returns here from every tool."));
    viewBtn->setChecked(true);
    QToolButton* measureBtn = makeToolButton(tr("Measure"), QStringLiteral("measure"),
        tr("Click atoms to measure: 2 = distance, 3 = angle, 4 = dihedral. "
           "Click a marked atom again to deselect; Esc clears. W A S D Q E rotate while "
           "the 3D view has the focus."));
    QToolButton* editBtn = makeToolButton(tr("Edit"), QStringLiteral("edit"),
        tr("Edit mode: click to select an atom, double-click for the whole molecule, "
           "drag to move (Shift = depth). W A S D Q E rotate the scene, with Shift they "
           "nudge the selection (Q/E = depth). Overlapping atoms turn red."));
    QToolButton* buildBtn = makeToolButton(tr("Build"), QStringLiteral("build"),
        tr("Molecule builder: click empty space to place an atom, click an "
           "atom to change its element, middle-click an atom to attach one, "
           "right-click an atom to delete it, drag atom to atom to bond, "
           "drag an atom onto empty space to move it. "
           "Keys H C N O S P F L(Cl) R(Br) pick the element. "
           "Arrow: fragments (dock onto a single selected atom) and bond tools."));
    toolGroup->addButton(viewBtn, int(InteractionMode::None));
    toolGroup->addButton(measureBtn, int(InteractionMode::Measure));
    toolGroup->addButton(editBtn, int(InteractionMode::Edit));
    toolGroup->addButton(buildBtn, int(InteractionMode::Build));
    connect(toolGroup, &QButtonGroup::idClicked, this, [this](int id) {
        switch (static_cast<InteractionMode>(id)) {
        case InteractionMode::Measure: setMeasurementMode(1); break;
        case InteractionMode::Edit:    setEditMode(true); break;
        case InteractionMode::Build:   setBuildMode(true); break;
        default:                       setInteractionMode(InteractionMode::None); break;
        }
    });
    // setChecked() does not emit idClicked, so mirroring cannot loop back.
    connect(this, &MoleculeViewer::interactionModeChanged, toolGroup, [toolGroup](InteractionMode m) {
        const InteractionMode shown = (m == InteractionMode::BondEdit) ? InteractionMode::Build : m;
        if (QAbstractButton* b = toolGroup->button(int(shown)))
            b->setChecked(true);
    });

    // Build dropdown: fragments (the fragment hangs on the mouse until a click drops it,
    // Shift+click drops a copy; with one selected atom a substituent docks onto it), then
    // the bond tools (formerly only in the Display panel's collapsed Tools section).
    buildBtn->setPopupMode(QToolButton::MenuButtonPopup);
    QMenu* buildMenu = new QMenu(buildBtn);
    const auto& library = build::fragmentLibrary();
    QString lastCategory;
    for (int i = 0; i < library.size(); ++i) {
        if (library[i].category != lastCategory) {
            lastCategory = library[i].category;
            buildMenu->addSection(lastCategory);
        }
        QAction* a = buildMenu->addAction(library[i].name);
        connect(a, &QAction::triggered, this, [this, i]() {
            startFragmentCarry(build::fragmentLibrary()[i]);
        });
    }
    buildMenu->addSection(tr("Bonds"));
    auto* bondGroup = new QActionGroup(buildMenu);
    bondGroup->setExclusionPolicy(QActionGroup::ExclusionPolicy::ExclusiveOptional);
    const QVector<QPair<int, QString>> bondTools = {
        { 1, tr("Add Bond (click two atoms)") },
        { 2, tr("Delete Bond (click two atoms)") },
        { 3, tr("Cycle Bond Order (click two atoms)") },
    };
    for (const auto& t : bondTools) {
        QAction* a = buildMenu->addAction(t.second);
        a->setCheckable(true);
        a->setData(t.first);
        bondGroup->addAction(a);
        connect(a, &QAction::triggered, this, [this, mode = t.first]() { setBondEditMode(mode); });
    }
    connect(this, &MoleculeViewer::bondEditModeChanged, bondGroup, [bondGroup](int mode) {
        for (QAction* a : bondGroup->actions())
            a->setChecked(a->data().toInt() == mode);
    });
    // Claude Generated 2026 - Builder preference (formerly in the Display panel's Tools
    // section). Read on open: the last session restores it after the bar is built.
    buildMenu->addSeparator();
    QAction* dockPreviewAct = buildMenu->addAction(tr("Live Docking Preview"));
    dockPreviewAct->setCheckable(true);
    dockPreviewAct->setToolTip(tr("While carrying a fragment near a bonding partner, show the "
                                  "final docked pose live instead of only on drop."));
    connect(dockPreviewAct, &QAction::toggled, this, [this](bool on) { setDockPreviewEnabled(on); });
    connect(buildMenu, &QMenu::aboutToShow, this, [this, dockPreviewAct]() {
        const QSignalBlocker block(dockPreviewAct);
        dockPreviewAct->setChecked(m_dockPreviewEnabled);
    });
    buildBtn->setMenu(buildMenu);

    // Element strip — visible only while Build mode is on (Claude Generated 2026).
    // Two-way sync with the viewer's build element (hotkeys move the highlight).
    auto* elementStrip = new ElementQuickBar;
    elementStrip->setVisible(false);
    elementStrip->setCurrentElement(m_buildElement);
    connect(elementStrip, &ElementQuickBar::elementPicked,
        this, &MoleculeViewer::setBuildElement);
    connect(this, &MoleculeViewer::buildElementChanged,
        elementStrip, &ElementQuickBar::setCurrentElement);
    connect(this, &MoleculeViewer::interactionModeChanged, elementStrip,
        [elementStrip](InteractionMode m) {
            elementStrip->setVisible(m == InteractionMode::Build);
        });
    panelLayout->addWidget(elementStrip);

    // New-scene button, Build mode only (Claude Generated 2026): empties the
    // scene right where the building happens (same action as File > New Scene).
    QToolButton* newSceneBtn = new QToolButton;
    newSceneBtn->setText(tr("New"));
    newSceneBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    newSceneBtn->setIcon(barIcon(QStringLiteral("new"), iconColor));
    newSceneBtn->setToolTip(tr("Clear the scene and build from scratch (the current "
                               "structure stays in Snapshots; undo with Ctrl+Z)."));
    newSceneBtn->setVisible(false);
    connect(newSceneBtn, &QToolButton::clicked, this, [this]() { emit newSceneRequested(); });
    panelLayout->addWidget(newSceneBtn);

    // Fill-container button, Build mode only (Claude Generated 2026): packs copies
    // of library molecules into a sphere or box, the quick way to set up a
    // gas-phase reaction scene.
    QToolButton* fillBtn = new QToolButton;
    fillBtn->setText(tr("Fill"));
    fillBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    fillBtn->setIcon(barIcon(QStringLiteral("new"), iconColor));
    fillBtn->setToolTip(tr("Fill a container with randomly placed copies of molecules "
                           "(for example N2 and H2 for ammonia synthesis)."));
    fillBtn->setVisible(false);
    connect(fillBtn, &QToolButton::clicked, this, [this]() { emit fillContainerRequested(); });
    panelLayout->addWidget(fillBtn);

    // Add-H button + open-valence label, Build mode only (Claude Generated 2026).
    QToolButton* addHBtn = new QToolButton;
    addHBtn->setText(tr("Add H"));
    addHBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    addHBtn->setIcon(barIcon(QStringLiteral("addh"), iconColor));
    addHBtn->setToolTip(tr("Saturate all open valences with hydrogens "
                           "(tetrahedral/trigonal/linear placement)."));
    addHBtn->setVisible(false);
    connect(addHBtn, &QToolButton::clicked, this, [this]() { addHydrogens(); });
    panelLayout->addWidget(addHBtn);

    QToolButton* cleanupBtn = new QToolButton;
    // Claude Generated 2026 - Renamed from "Clean up": that read like clearing
    // the scene; this is the short relaxation. Clearing = the New button / File
    // menu's New Scene.
    cleanupBtn->setText(tr("Relax"));
    cleanupBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    cleanupBtn->setIcon(barIcon(QStringLiteral("clean"), iconColor));
    cleanupBtn->setToolTip(tr("Relax the built structure with a short geometry "
                              "optimization (current method, ~50 steps)."));
    cleanupBtn->setVisible(false);
    connect(cleanupBtn, &QToolButton::clicked, this, [this]() { emit cleanupRequested(); });
    panelLayout->addWidget(cleanupBtn);

    QLabel* valenceLabel = new QLabel;
    valenceLabel->setVisible(false);
    panelLayout->addWidget(valenceLabel);
    auto updateValenceLabel = [this, valenceLabel]() {
        if (!buildMode()) {
            valenceLabel->setVisible(false);
            return;
        }
        const int open = openValenceCount();
        valenceLabel->setVisible(true);
        if (open > 0) {
            valenceLabel->setText(tr("%1 open valence%2").arg(open).arg(open == 1 ? "" : "s"));
            valenceLabel->setStyleSheet(QStringLiteral("QLabel { color: #e0a030; border: none; }"));
        } else {
            valenceLabel->setText(tr("✓ saturated"));
            valenceLabel->setStyleSheet(QStringLiteral("QLabel { color: #4caf50; border: none; }"));
        }
    };
    connect(this, &MoleculeViewer::interactionModeChanged, valenceLabel,
        [addHBtn, cleanupBtn, newSceneBtn, fillBtn, updateValenceLabel](InteractionMode m) {
            addHBtn->setVisible(m == InteractionMode::Build);
            cleanupBtn->setVisible(m == InteractionMode::Build);
            newSceneBtn->setVisible(m == InteractionMode::Build);
            fillBtn->setVisible(m == InteractionMode::Build);
            updateValenceLabel();
        });
    connect(this, &MoleculeViewer::moleculeUpdated, valenceLabel,
        [updateValenceLabel](const QVector<MoleculeViewer::Atom>&,
            const QVector<MoleculeViewer::Bond>&) { updateValenceLabel(); });

    panelLayout->addWidget(createSeparator());

    // NCI toggle — quick access to the non-covalent interaction overlay (Claude
    // Generated 2026). Click toggles; the dropdown arrow picks the source. The
    // source menu is injected by MainWindow (setNciQuickMenu), which owns the
    // last-source memory and the analysis worker paths.
    m_nciButton = new QToolButton;
    m_nciButton->setText(tr("NCI"));
    m_nciButton->setCheckable(true);
    m_nciButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_nciButton->setIcon(barIcon(QStringLiteral("nci"), iconColor));
    m_nciButton->setPopupMode(QToolButton::MenuButtonPopup);
    m_nciButton->setToolTip(tr("Show non-covalent interactions (hydrogen/halogen bonds, "
                               "pi stacking, contacts). Arrow: choose the source. Shortcut: N"));
    m_nciButton->setChecked(m_nciSource != 0);
    connect(m_nciButton, &QToolButton::clicked, this, [this]() { emit nciToggleRequested(); });
    connect(this, &MoleculeViewer::nciSourceChanged, m_nciButton, [this](int source) {
        const bool on = (source != 0);
        if (m_nciButton->isChecked() != on) {
            m_nciButton->blockSignals(true);
            m_nciButton->setChecked(on);
            m_nciButton->blockSignals(false);
        }
    });
    panelLayout->addWidget(m_nciButton);

    // Claude Generated 2026 - Quick toggles next to NCI, icon only; the host attaches the
    // shared actions/menus in setQuickAccess() (tooltips name the keys).
    auto makeQuickButton = [&](const QString& icon, const QString& tip, bool checkable) {
        auto* b = new QToolButton;
        b->setIcon(barIcon(icon, iconColor));
        b->setToolTip(tip);
        b->setCheckable(checkable);
        if (!checkable)
            b->setPopupMode(QToolButton::InstantPopup);
        panelLayout->addWidget(b);
        return b;
    };
    m_hbondButton = makeQuickButton(QStringLiteral("hbond"),
        tr("Hydrogen bonds in the NCI overlay (switches the overlay on). Shortcut: Shift+N"), true);
    m_hydrogenButton = makeQuickButton(QStringLiteral("hydrogen"),
        tr("Hydrogens: all, polar only (C-H hidden) or none. Display only. Shortcut: H"), false);
    m_moleculesButton = makeQuickButton(QStringLiteral("molecules"),
        tr("Hide molecules by kind (solvent etc.). Display only."), false);
    m_styleButton = makeQuickButton(QStringLiteral("style"),
        tr("Render style: ball and stick, space filling, wireframe, sticks. Keys 1-4"), false);

    panelLayout->addWidget(createSeparator());

    // Look: colour scheme and the way into the detailed display settings.
    m_lookButton = new QToolButton;
    m_lookButton->setText(tr("Look"));
    m_lookButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_lookButton->setIcon(barIcon(QStringLiteral("look"), iconColor));
    m_lookButton->setPopupMode(QToolButton::InstantPopup);
    m_lookButton->setToolTip(tr("Colour scheme and detailed display settings"));
    panelLayout->addWidget(m_lookButton);

    // Photo — one-click image export (no dialog). Sibling of Measure/Edit; the host
    // supplies the working dir + operator settings via quickExportRequested.
    QToolButton* photoBtn = new QToolButton;
    photoBtn->setText(tr("Photo"));
    photoBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    photoBtn->setIcon(barIcon(QStringLiteral("photo"), iconColor));
    photoBtn->setToolTip(tr("Quick export: save a PNG (2× view, metadata embedded) to the "
                            "working folder without a dialog. Arrow: background options. "
                            "Ctrl+Shift+E opens the full dialog."));
    connect(photoBtn, &QToolButton::clicked, this, [this] { emit quickExportRequested(); });
    // Claude Generated 2026 - Background options moved from two permanent bar
    // widgets (checkbox + combo) into the button's dropdown menu.
    photoBtn->setPopupMode(QToolButton::MenuButtonPopup);
    QMenu* photoMenu = new QMenu(photoBtn);
    QAction* photoTranspAct = photoMenu->addAction(tr("Transparent background"));
    photoTranspAct->setCheckable(true);
    photoTranspAct->setChecked(m_photoTransparent);
    photoMenu->addSeparator();
    auto* photoBgGroup = new QActionGroup(photoMenu);
    const QVector<QPair<QString, QColor>> photoBgs = {
        { tr("Scene background"), QColor() },  // invalid = scene colour
        { tr("White"), QColor(Qt::white) },
        { tr("Black"), QColor(Qt::black) },
        { tr("Light grey"), QColor(0xDD, 0xDD, 0xDD) },
        { tr("Dark grey"), QColor(0x28, 0x28, 0x28) },
    };
    for (const auto& bg : photoBgs) {
        QAction* a = photoMenu->addAction(bg.first);
        a->setCheckable(true);
        a->setChecked(!bg.second.isValid());
        a->setEnabled(!m_photoTransparent);
        photoBgGroup->addAction(a);
        connect(a, &QAction::triggered, this, [this, color = bg.second]() { m_photoBgColor = color; });
    }
    m_photoBgColor = QColor();
    connect(photoTranspAct, &QAction::toggled, this, [this, photoBgGroup](bool on) {
        m_photoTransparent = on;
        for (QAction* a : photoBgGroup->actions())
            a->setEnabled(!on);
    });
    photoBtn->setMenu(photoMenu);
    panelLayout->addWidget(photoBtn);


    // Clash status + auto-resolve (visible only in Edit mode). Claude Generated 2026.
    QLabel* clashLabel = new QLabel;
    clashLabel->setVisible(false);
    panelLayout->addWidget(clashLabel);

    QPushButton* resolveBtn = new QPushButton(tr("Resolve clashes"));
    resolveBtn->setToolTip(tr("Translate the selection away from the rest until it no longer overlaps."));
    resolveBtn->setVisible(false);
    connect(resolveBtn, &QPushButton::clicked, this, [this] { resolveClashes(); });
    panelLayout->addWidget(resolveBtn);

    // Claude Generated 2026 - Clashes are computed in Edit and Build (red atoms), so the
    // count shows in both; resolving moves the selection, which only Edit has.
    connect(this, &MoleculeViewer::collisionCountChanged, this,
        [this, clashLabel, resolveBtn](int n) {
            clashLabel->setVisible(editMode() || buildMode());
            resolveBtn->setVisible(editMode() && n > 0);
            if (n > 0) {
                clashLabel->setText(tr("⚠ %1 clash%2").arg(n).arg(n == 1 ? QString() : tr("es")));
                clashLabel->setStyleSheet(QStringLiteral("QLabel { color: #e63c3c; font-weight: bold; border: none; }"));
            } else {
                clashLabel->setText(tr("✓ no clashes"));
                clashLabel->setStyleSheet(QStringLiteral("QLabel { color: #4caf50; border: none; }"));
            }
        });
    connect(this, &MoleculeViewer::interactionModeChanged, this,
        [clashLabel, resolveBtn](InteractionMode m) {
            clashLabel->setVisible(m == InteractionMode::Edit || m == InteractionMode::Build);
            if (m != InteractionMode::Edit)
                resolveBtn->setVisible(false);
        });

    // The detailed display settings are reached through Look ▸ Details… (the former
    // "Display" button at this end of the bar).
    panelLayout->addStretch();
}

// Claude Generated 2026 - Attach the host's shared hydrogen-bond action and the
// hydrogen / render-style / look menus to the bar's quick-access buttons.
void MoleculeViewer::setQuickAccess(QAction* hbondToggle, QMenu* hydrogenMenu, QMenu* moleculesMenu,
    QMenu* styleMenu, QMenu* lookMenu)
{
    if (m_moleculesButton)
        m_moleculesButton->setMenu(moleculesMenu);
    if (m_hbondButton && hbondToggle) {
        m_hbondButton->setChecked(hbondToggle->isChecked());
        connect(m_hbondButton, &QToolButton::clicked, hbondToggle, &QAction::trigger);
        connect(hbondToggle, &QAction::toggled, m_hbondButton, &QToolButton::setChecked);
    }
    if (m_hydrogenButton)
        m_hydrogenButton->setMenu(hydrogenMenu);
    if (m_styleButton)
        m_styleButton->setMenu(styleMenu);
    if (m_lookButton)
        m_lookButton->setMenu(lookMenu);
}

// Claude Generated 2026 - OpenXR output. The headset renders this viewer's SceneController
// (VrSession mirrors its instance tables), so structure, positions, selection and overlays need
// no extra calls here; a controller-ray pick in the headset selects the atom like a mouse pick.
bool MoleculeViewer::setVrActive(bool on)
{
#ifdef QURCUMA_HAS_XR
    if (on == (m_vr != nullptr))
        return true;
    if (!on) {
        // Synchronous: the session's QML engine binds to m_scene and must go first. Never called
        // from inside the session's own QML handlers (ended() is queued below).
        delete m_vr;
        m_vr = nullptr;
        // a headset grab held when the session ended must not keep pulling
        emit atomGrabReleased(VrSession::RightGrabSource);
        emit atomGrabReleased(VrSession::LeftGrabSource);
        emit vrActiveChanged(false);
        return true;
    }
    m_vr = new VrSession(m_scene, this);
    m_vr->setHandInput(m_vrHandInput);   // before start(): the scene is laid out for the right mode
    m_vr->setWalkSpeedLevel(m_vrWalkSpeedLevel);
    m_vr->setTextSizeLevel(m_vrTextSizeLevel);
    m_vr->setLanguage(m_vrLanguage);
    if (!m_vr->start()) {
        delete m_vr;
        m_vr = nullptr;
        return false;
    }
    // The session falls back to "en" when the chosen translation cannot be loaded; the desktop menu
    // and Settings follow the language the headset really shows (the connect below comes too late).
    setVrLanguage(m_vr->language());
    connect(m_vr, &VrSession::atomPicked, this, [this](int index) {
        if (index < 0)
            clearSelection();
        else
            selectAtom(index, false);
    });
    // Queued: ended() comes from XrView.onSessionEnded, and the engine cannot be deleted inside it.
    connect(m_vr, &VrSession::ended, this, [this, session = m_vr] {
        if (m_vr == session)
            setVrActive(false);
    }, Qt::QueuedConnection);
    // Grab: the headset sends the displacement of the controller target from the atom; this is the
    // same spring as the mouse drag (force ~ displacement * grabStrength, Angstrom -> Bohr).
    connect(m_vr, &VrSession::grabForce, this, [this](int source, int atom, QVector3D displacement) {
        if (!m_simulationActive)
            return;
        static constexpr float Angstrom2Bohr = 1.8897259886f;
        const QVector3D force = displacement * Angstrom2Bohr * float(m_grabStrength);
        // curcuma adds force to the gradient; accel = -gradient, so negate (as in the mouse path)
        emit atomForceRequested(source, atom, -force, m_grabAlpha, m_grabMaxShells);
    });
    connect(m_vr, &VrSession::fileRequested, this, &MoleculeViewer::vrFileRequested);
    // The input mode can be switched in the headset (View panel, or B / Y in hands mode).
    connect(m_vr, &VrSession::handInputChanged, this, [this] { setVrHandInput(m_vr->handInput()); });
    connect(m_vr, &VrSession::walkSpeedLevelChanged, this, [this] { setVrWalkSpeedLevel(m_vr->walkSpeedLevel()); });
    connect(m_vr, &VrSession::textSizeLevelChanged, this, [this] { setVrTextSizeLevel(m_vr->textSizeLevel()); });
    connect(m_vr, &VrSession::languageChanged, this, [this] { setVrLanguage(m_vr->language()); });
    connect(m_vr, &VrSession::grabReleased, this, [this](int source) { emit atomGrabReleased(source); });
    connect(m_vr, &VrSession::command, this, [this](const QString& name) {
        if (name == QLatin1String("playPause"))
            toggleAnimation();
        else if (name == QLatin1String("nextFrame"))
            nextFrame();
        else if (name == QLatin1String("previousFrame"))
            previousFrame();
        else if (name == QLatin1String("grabUp"))
            m_grabStrength *= 1.25;
        else if (name == QLatin1String("grabDown"))
            m_grabStrength *= 0.8;
        else if (name.startsWith(QLatin1String("sim")))
            emit vrSimulationCommand(name);
        updateVrStatus();
    });
    // Play/pause from the desktop bar or the headset updates the transport panel's label.
    connect(this, &MoleculeViewer::animationStateChanged, m_vr, [this] { updateVrStatus(); });
    m_vr->setSimulationActive(m_simulationActive);
    m_vr->setSimulationStatus(m_vrSimPaused, m_vrSimMessage, m_vrSimAborted);
    m_vr->setSimulationMode(m_vrSimMode);
    m_vr->setStructure(m_vrStructureFile, m_vrStructureTitle);
    m_vr->setTemperature(m_vrTemperature);
    m_vr->setSystemTemperature(m_vrSystemTemperature);
    m_vr->setTemperatureRange(m_vrTemperatureMin, m_vrTemperatureMax);
    m_vr->setMethod(m_vrMethod);
    m_vr->setStartDirectory(m_vrStartDir);
    m_vr->setSurroundings(m_vrPanorama, m_vrSurroundings, m_vrSurroundingsScale);
    updateVrStatus();
    emit vrActiveChanged(true);
    return true;
#else
    Q_UNUSED(on);
    return false;
#endif
}

// Claude Generated 2026 - Status of the in-headset panels: frame, playback, selection and grab
// strength, as one text (statusText) and as separate properties (VrSession::setStatus).
void MoleculeViewer::updateVrStatus()
{
#ifdef QURCUMA_HAS_XR
    if (!m_vr)
        return;
    QString sel;
    if (!m_selectedAtoms.isEmpty() && m_currentFrame >= 0 && m_currentFrame < m_trajectoryAtoms.size()) {
        const QVector<Atom>& atoms = m_trajectoryAtoms[m_currentFrame];
        const int first = m_selectedAtoms.first();
        if (first >= 0 && first < atoms.size())
            sel = QStringLiteral("%1 #%2").arg(atoms[first].element).arg(first);
        if (m_selectedAtoms.size() > 1)
            sel += QStringLiteral(" (+%1)").arg(m_selectedAtoms.size() - 1);
    }
    m_vr->setStatusText(QStringLiteral("Frame %1 / %2\nSelected: %3\nGrab strength: %4")
            .arg(m_currentFrame + 1)
            .arg(m_frameCount)
            .arg(sel.isEmpty() ? QStringLiteral("-") : sel)
            .arg(m_grabStrength, 0, 'f', 3));
    m_vr->setStatus(m_currentFrame, m_frameCount, m_isAnimating, sel, m_grabStrength);
#endif
}

void MoleculeViewer::setVrSimulationStatus(bool paused, const QString& message, bool aborted)
{
    m_vrSimPaused = paused;
    m_vrSimMessage = message;
    m_vrSimAborted = aborted;
#ifdef QURCUMA_HAS_XR
    if (m_vr)
        m_vr->setSimulationStatus(paused, message, aborted);
#endif
}

// Claude Generated 2026 - Kind of the active run, lights the MD or Opt button in the headset.
void MoleculeViewer::setVrSimulationMode(const QString& mode)
{
    m_vrSimMode = mode;
#ifdef QURCUMA_HAS_XR
    if (m_vr)
        m_vr->setSimulationMode(mode);
#endif
}

// Claude Generated 2026 - Structure named on the headset's Structure panel.
void MoleculeViewer::setVrStructure(const QString& fileName, const QString& title)
{
    m_vrStructureFile = fileName;
    m_vrStructureTitle = title;
#ifdef QURCUMA_HAS_XR
    if (m_vr)
        m_vr->setStructure(fileName, title);
#endif
}

void MoleculeViewer::setVrStartDirectory(const QString& dir)
{
    m_vrStartDir = dir;
#ifdef QURCUMA_HAS_XR
    if (m_vr)
        m_vr->setStartDirectory(dir);
#endif
}

// Claude Generated 2026 - Headset input mode; kept for the next session when none runs.
void MoleculeViewer::setVrHandInput(bool on)
{
    if (on == m_vrHandInput)
        return;
    m_vrHandInput = on;
#ifdef QURCUMA_HAS_XR
    if (m_vr)
        m_vr->setHandInput(on);
#endif
    emit vrHandInputChanged(on);
}

// Claude Generated 2026 - Headset comfort levels (UX test 2026-10); kept for the next session.
void MoleculeViewer::setVrWalkSpeedLevel(int level)
{
    level = qBound(0, level, 2);
    if (level == m_vrWalkSpeedLevel)
        return;
    m_vrWalkSpeedLevel = level;
#ifdef QURCUMA_HAS_XR
    if (m_vr)
        m_vr->setWalkSpeedLevel(level);
#endif
    emit vrWalkSpeedLevelChanged(level);
}

void MoleculeViewer::setVrTextSizeLevel(int level)
{
    level = qBound(0, level, 2);
    if (level == m_vrTextSizeLevel)
        return;
    m_vrTextSizeLevel = level;
#ifdef QURCUMA_HAS_XR
    if (m_vr)
        m_vr->setTextSizeLevel(level);
#endif
    emit vrTextSizeLevelChanged(level);
}

// Claude Generated 2026 - Headset panel language; kept for the next session when none runs.
void MoleculeViewer::setVrLanguage(const QString& code)
{
    if (code == m_vrLanguage)
        return;
    m_vrLanguage = code;
#ifdef QURCUMA_HAS_XR
    if (m_vr) {
        m_vr->setLanguage(code);
        m_vrLanguage = m_vr->language();   // "en" when the translation could not be loaded
    }
#endif
    emit vrLanguageChanged(m_vrLanguage);
}

// Claude Generated 2026 - Guided tutorial in the headset, started from the desktop (demo supervisor).
bool MoleculeViewer::startVrTutorial()
{
#ifdef QURCUMA_HAS_XR
    if (m_vr) {
        m_vr->startTutorial();
        return true;
    }
#endif
    return false;
}

// Claude Generated 2026 - Sky box panorama and 3D surroundings of the headset scene.
void MoleculeViewer::setVrSurroundings(const QString& panoramaPath, const QString& scenePath, double sceneScale)
{
    m_vrPanorama = panoramaPath;
    m_vrSurroundings = scenePath;
    m_vrSurroundingsScale = sceneScale;
#ifdef QURCUMA_HAS_XR
    if (m_vr)
        m_vr->setSurroundings(panoramaPath, scenePath, sceneScale);
#endif
}

void MoleculeViewer::setVrTemperature(double kelvin)
{
    m_vrTemperature = kelvin;
#ifdef QURCUMA_HAS_XR
    if (m_vr)
        m_vr->setTemperature(kelvin);
#endif
}

// Claude Generated 2026 - System temperature of the running MD, below the headset thermostat.
void MoleculeViewer::setVrSystemTemperature(double kelvin)
{
    m_vrSystemTemperature = kelvin;
#ifdef QURCUMA_HAS_XR
    if (m_vr)
        m_vr->setSystemTemperature(kelvin);
#endif
}

void MoleculeViewer::setVrTemperatureRange(double minimum, double maximum)
{
    m_vrTemperatureMin = minimum;
    m_vrTemperatureMax = maximum;
#ifdef QURCUMA_HAS_XR
    if (m_vr)
        m_vr->setTemperatureRange(minimum, maximum);
#endif
}

void MoleculeViewer::setVrMethod(const QString& key)
{
    m_vrMethod = key;
#ifdef QURCUMA_HAS_XR
    if (m_vr)
        m_vr->setMethod(key);
#endif
}
