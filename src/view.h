// viewer.h
#ifndef MOLECULEVIEWER_H
#define MOLECULEVIEWER_H

// Claude Generated 2026 - Renderer migration: MoleculeViewer is now backed by Qt
// Quick 3D (Vulkan RHI) via an embedded QQuickWidget + SceneController, replacing the
// former Qt3D implementation. The PUBLIC API (Atom/Bond, setters/getters, signals,
// slots) is preserved verbatim so MainWindow and all consumers are unaffected.
#include <QWidget>
#include <QSlider>
#include <QLabel>
#include <QSpinBox>
#include <QFrame>
#include <QColor>
#include <QElapsedTimer>
#include <QTimer>
#include <QQuaternion>
#include <QVector3D>
#include <QHash>
#include <QPair>
#include <QSet>
#include <QVector>
#include "core/moleculedata.h"  // Claude Generated 2026 - Atom/Bond records (see the alias below)
#include "simulationframe.h"  // Claude Generated - Zero-copy simulation payload
#include "viewpreset.h"  // Claude Generated 2026 - reproducible camera/display presets
#include "imagemetadata.h"  // Claude Generated 2026 - export image provenance
#include "displaysettings.h"  // Claude Generated 2026 - no longer via viewpreset.h
#include "look.h"  // Claude Generated 2026 - Looks (UX stage 3)
#include "ncitypes.h"  // Claude Generated 2026 - non-covalent interaction results

class SelectionManager;  // Forward declaration
namespace build { struct Fragment; }  // Claude Generated 2026 - fragmentlibrary.h
class MeasurementOverlay;  // Claude Generated - Phase 2B (Quick3D port pending, M2)
class BondEditor;  // Claude Generated - Phase 4B - Forward declaration
class PerformanceOptimizer;  // Claude Generated - LOD wire-up
class SceneController;  // Claude Generated 2026 - Qt Quick 3D scene view-model
class VrSession;        // Claude Generated 2026 - OpenXR headset output (QURCUMA_HAS_XR)
class QMenu;
class QToolButton;
class Settings;  // Claude Generated 2026 - operator metadata + view presets for export
class QQuickWidget;
class QQuickWindow;

/// Grab source of the desktop mouse (VR hands use 1 = right, 2 = left). Claude Generated 2026.
constexpr int kMouseGrabSource = 0;

class MoleculeViewer : public QWidget
{
    Q_OBJECT

public:
    // Claude Generated - Rendering modes for molecular visualization
    // Claude Generated 2026 - One exclusive interaction mode instead of parallel
    // bool/int flags with pairwise resets (which produced stale-UI bugs). Measure
    // and BondEdit keep an int sub-state (measurement type, bond-edit action) that
    // is valid only while their mode is active. Build is the molecule builder.
    enum class InteractionMode {
        None,      // plain viewing: click selects, drag rotates
        Edit,      // move/copy/delete atoms (coordinate editing)
        Measure,   // click atoms to measure distance/angle/dihedral
        BondEdit,  // click two atoms to add/delete/cycle a bond
        Build      // molecule builder: place atoms, draw bonds
    };

    enum class RenderingMode {
        BallAndStick,    // Default: Atoms as spheres, bonds as cylinders
        Wireframe,       // Only bonds (thin cylinders)
        SpaceFilling,    // Van der Waals spheres only
        SticksOnly       // Thin cylinders for bonds, no atom spheres
    };

    // Claude Generated - Phase 4A: Material rendering modes
    enum class MaterialMode {
        Phong,           // Traditional Phong lighting (default)
        PBR              // Physically-Based Rendering (Cook-Torrance)
    };

    // Claude Generated - Color schemes for atom coloring
    enum class ColorScheme {
        CPK,            // Standard CPK colors (element-based)
        Monochrome,     // Single color (uniform gray)
        ByCharge,       // Color by atomic charge (if available)
        Custom,         // User-defined colors
        ByType          // Color by bead/residue type label (coarse-grained VTF)
        // NOTE: append new schemes at the end — the numeric value is persisted
        // in VisualizationSettings::colorScheme.
    };

    // Claude Generated 2026 - Where the "By Charge" scheme takes its charges from. MainWindow
    // computes them (ChargeWorker) or takes them from an opened wavefunction file.
    enum class ChargeSource {
        Eeq = 0,  // GFN-FF EEQ charges
        Sqm = 1   // GFN2 Mulliken charges
    };

    // Claude Generated 2026 - Per-atom text labels drawn as a 2D overlay.
    enum class AtomLabel {
        None,           // no labels
        Element,        // element symbol (bead type when there is no element)
        Type,           // bead/residue type label (coarse-grained VTF)
        Index           // 0-based atom index
    };

    // Claude Generated 2026 - The records themselves live in core/moleculedata.h so
    // parsers and tools can use them without including this QWidget header. These
    // aliases keep every `MoleculeViewer::Atom` / `::Bond` spelling in the tree valid.
    using Atom = moldata::Atom;
    using Bond = moldata::Bond;

    // Claude Generated 2026 - Which hydrogens are drawn (visual only). Polar follows the
    // skeletal-formula convention: H bonded only to carbon is hidden. See
    // SceneController::computeHydrogenMask for the rule.
    enum class HydrogenDisplay {
        All = 0,
        Polar = 1,
        None = 2
    };

    explicit MoleculeViewer(QWidget *parent = nullptr);
    ~MoleculeViewer();

    void addMolecule(const QVector<Atom>& atoms, const QVector<Bond>& bonds);
    void addMolecule(const QVector<Atom>& atoms) { addMolecule(atoms, {}); }

    /// Claude Generated 2026 - Merge a molecule into the current scene (single frame
    /// only): append its atoms/bonds, select them, and start placement (no camera jump).
    /// Append atoms+bonds to the current frame. startPlacement=true (merge from
    /// file/paste) switches to Edit mode so the new atoms can be dragged into
    /// place; the builder passes false to stay in Build mode. Claude Generated 2026.
    /// @p existingPositions, when it has one entry per atom already in the frame,
    /// moves those atoms first (a container fill whose neighbours gave way), in the
    /// same undo step. @p bondsComplete: @p bonds is the whole bond list even when
    /// empty (a fill of single atoms), so no bonds are detected across the new atoms.
    void appendMolecule(const QVector<Atom>& atoms, const QVector<Bond>& bonds,
        bool startPlacement = true, const QVector<QVector3D>& existingPositions = {},
        bool bondsComplete = false);

    /// Per-structure overlay descriptor for setOverlayWorkspace() (RMSD workspace). Claude Generated 2026.
    struct OverlaySpec {
        QVector<Atom> atoms;
        QColor tint;
        float sizeScale = 0.8f;
        bool visible = true;
    };

    /**
     * @brief Replace the whole RMSD overlay set in one call (workspace rebuild).
     *
     * The reference structure is drawn as the primary molecule; every entry in
     * @p overlays is an aligned structure that inherits the global display styles plus
     * its own colour tint / size / visibility. @p refVisible hides/shows the primary.
     * @p refTint (Claude Generated 2026) gives the reference the same colour it would
     * show as an overlay (invalid QColor() = plain colour scheme, the pre-existing
     * behaviour). @p resetView true => the reference changed: the primary is reset to
     * @p refAtoms (camera reframes). false => only the overlay set changed: the primary
     * is left untouched (no camera jump). Empty @p refAtoms with resetView=false just
     * clears the overlays (keeps the current primary).
     */
    void setOverlayWorkspace(const QVector<Atom>& refAtoms, const QVector<Bond>& refBonds,
        bool refVisible, const QColor& refTint, const QVector<OverlaySpec>& overlays,
        bool resetView);

    // Cheap per-overlay live edits (index into the current overlay set; no geometry rebuild).
    void setOverlayTint(int index, const QColor& tint);
    void setOverlaySize(int index, float sizeScale);
    void setOverlayVisible(int index, bool visible);
    void setPrimaryVisible(bool visible);   // hide/show the reference (primary) structure
    /// Claude Generated (Dec 2026) - mark the atoms (zero-based) and bond lengths a simulation holds.
    void setHeldMarkers(const QVector<int>& atoms, const QVector<QPair<int, int>>& bonds);
    void setPrimaryTint(const QColor& tint);  // Claude Generated 2026 - see setOverlayWorkspace
    void clearOverlays();
    int overlayCount() const;

private:
    int addOverlay(const QVector<Atom>& targetAtoms, const QColor& tint, float sizeScale,
        const QVector<Bond>& targetBonds = {});

public:

    void resetSimDirty() { m_moleculeDirty = false; m_ffTopologyVersion = -1; }

    /**
     * @brief Claude Generated 2026 - P0 GUI-side timing (docs/WP-performance.md).
     * Mirrors SimulationWorker's existing "Performance" checkbox/interval (which
     * only times the physics step on the worker thread): reports the two GUI-side
     * costs per live frame - bond re-detection and the rest of the scene rebuild
     * (SceneController::updatePositions/rebuildGeometry, NCI, walls) - as a qDebug
     * summary every @p interval frames, same style as the worker's own summary.
     * Wired from the same "Performance" checkbox in MainWindow::wireSimulationWorker.
     */
    void setPerformanceAnalysis(bool enabled, int interval);

    // Claude Generated - Visual settings setters
    void setRenderingMode(RenderingMode mode);
    RenderingMode getRenderingMode() const { return m_renderingMode; }

    void setMaterialMode(MaterialMode mode);
    MaterialMode getMaterialMode() const { return m_materialMode; }

    void setGlowIntensity(float intensity);
    float getGlowIntensity() const { return m_glowIntensity; }

    void setColorScheme(ColorScheme scheme);
    ColorScheme getColorScheme() const { return m_colorScheme; }
    // Claude Generated 2026 - Charge source of "By Charge" and a one-line state ("EEQ charges,
    // 12 ms", "computing ...") that the Display panel shows under its source selector.
    void setChargeSource(ChargeSource source);
    ChargeSource chargeSource() const { return m_chargeSource; }
    void setChargeStatus(const QString& text);
    QString chargeStatus() const { return m_chargeStatus; }

    // Claude Generated 2026 - Per-atom overlay labels (element/type/index).
    void setAtomLabelMode(AtomLabel mode);
    AtomLabel getAtomLabelMode() const { return m_atomLabelMode; }  // Claude Generated 2026
    void setLabelSelectionOnly(bool on);  // true = only label selected atoms

    // Claude Generated 2026 - Hydrogen display quick toggle. Build mode always shows
    // every H (placing and bonding needs them); the chosen mode returns on leaving it.
    void setHydrogenDisplay(HydrogenDisplay mode);
    HydrogenDisplay getHydrogenDisplay() const { return m_hydrogenDisplay; }
    void cycleHydrogenDisplay();  // All -> Polar -> None -> All

    // Claude Generated 2026 - Hide molecules by kind (solvent etc.), display only. Kinds are
    // fragment formulas of the current structure; the choice is reset when a new structure
    // is loaded (setTrajectoryData) and, like the H display, ignored in Build mode.
    QVector<QPair<QString, int>> moleculeKinds() const;  // formula, count; most numerous first
    void setHiddenMoleculeKinds(const QSet<QString>& formulas);
    QSet<QString> hiddenMoleculeKinds() const { return m_hiddenMoleculeKinds; }

    void setAtomTransparency(float alpha);  // 0.0 (transparent) to 1.0 (opaque)
    float getAtomTransparency() const { return m_atomTransparency; }

    void setAtomShininess(float shininess);
    float getAtomShininess() const { return m_atomShininess; }

    void setAtomScaleFactor(float scale);  // Global atom size multiplier
    float getAtomScaleFactor() const { return m_atomScaleFactor; }

    void setBondThickness(float thickness);
    float getBondThickness() const { return m_bondThickness; }

    // Claude Generated - Fog/Depth effect
    void setFogEnabled(bool enabled);
    bool getFogEnabled() const { return m_fogEnabled; }
    void setFogIntensity(float intensity);   // fog strength (density)
    float getFogIntensity() const { return m_fogIntensity; }
    void setFogDistance(float distance);     // where the fog starts (0=near .. 1=far)
    float getFogDistance() const { return m_fogDistance; }

    // Claude Generated - Phase 5A: SSAO post-processing
    void setSSAOEnabled(bool enabled);
    bool getSSAOEnabled() const { return m_ssaoEnabled; }
    void setSSAOIntensity(float intensity);
    float getSSAOIntensity() const { return m_ssaoIntensity; }
    void setSSAORadius(float radius);
    float getSSAORadius() const { return m_ssaoRadius; }
    void setSSAOBias(float bias);
    float getSSAOBias() const { return m_ssaoBias; }

    // Claude Generated - Phase 5B: Bloom and HDR post-processing
    void setBloomEnabled(bool enabled);
    bool getBloomEnabled() const { return m_bloomEnabled; }
    void setBloomThreshold(float threshold);
    float getBloomThreshold() const { return m_bloomThreshold; }
    void setBloomIntensity(float intensity);
    float getBloomIntensity() const { return m_bloomIntensity; }
    void setHDREnabled(bool enabled);
    bool getHDREnabled() const { return m_hdrEnabled; }
    void setExposure(float exposure);
    float getExposure() const { return m_exposure; }

    // Claude Generated 2026 - Rotation mode toggle (Model vs. Camera-Orbit)
    enum class RotationMode {
        Model = 0,        // Rotate molecule, camera stays put (default)
        CameraOrbit = 1   // Rotate camera around molecule center
    };
    void setRotationMode(int mode);
    int getRotationMode() const { return static_cast<int>(m_rotationMode); }

    // Claude Generated 2026 - Configurable GPU-instancing threshold (kept for API
    // compatibility; Quick3D always instances, so this is informational only).

    // Frame navigation support for trajectories
    void setFrameCount(int frameCount) { m_frameCount = frameCount; }
    int getFrameCount() const { return m_frameCount; }
    void setCurrentFrame(int frameIndex) { m_currentFrame = frameIndex; }
    int getCurrentFrame() const { return m_currentFrame; }

    // Trajectory data (XYZ, VTF, etc.) — call with multiple frames
    void setTrajectoryData(const QVector<QVector<Atom>>& atoms, const QVector<QVector<Bond>>& bonds);

public slots:
    void resetView();
    void resetViewToMolecule();  // Reset to molecule center (fallback to default if none loaded)
    void centerAtOrigin();       // Translate all frames so COM = origin, reset camera
    void showFrame(int frameIndex);  // Show specific frame
    void nextFrame();               // Show next frame
    void previousFrame();           // Show previous frame
    void firstFrame();              // Jump to the first frame (Claude Generated 2026)
    void lastFrame();               // Jump to the last frame (Claude Generated 2026)

    // Claude Generated - Screenshot/Export functionality
    void saveScreenshot(const QString& filename, int scaleFactor = 1);
    void saveScreenshotDialog();
    /// High-quality image export: render the scene offscreen at an arbitrary resolution
    /// (true supersampling, not upscaling) and save it. @p background: 0 = scene colour,
    /// 1 = white, 2 = transparent (alpha PNG). Claude Generated 2026.
    /// High-quality image export: render the scene offscreen at an arbitrary resolution
    /// (true supersampling, not upscaling) and save it. @p background: 0 = scene colour,
    /// 1 = white, 2 = transparent (alpha PNG). @p metadata is written as PNG text chunks.
    /// Claude Generated 2026.
    /// @p background: 0 = scene colour, 1 = white, 2 = transparent, 3 = @p bgColor.
    bool exportImage(const QString& path, int width, int height, int background, bool ssaa,
                     const ImageMetadata& metadata, const QColor& bgColor = QColor());
    void exportImageDialog(const QString& startDir = QString(), Settings* settings = nullptr);

    /// Quick, dialog-free export (the viewer-bar "Photo" button): saves
    /// <stem>_<timestamp>.png (transparent, 2× viewport, metadata embedded) into
    /// @p startDir and emits imageExported(). Returns the saved path, or an empty
    /// string on failure. Claude Generated 2026.
    QString quickExportImage(const QString& startDir = QString(), Settings* settings = nullptr);

    // Claude Generated - Trajectory animation
    void startAnimation();
    void stopAnimation();
    void toggleAnimation();  // play/pause in one action (Claude Generated 2026)
    bool isAnimating() const { return m_isAnimating; }
    /// True when the 3D viewport (window container) has keyboard focus — gate for
    /// the playback keys so they never steal arrows from lists. Claude Generated 2026.
    bool viewportHasFocus() const;
    void setAnimationFPS(int fps);
    int getAnimationFPS() const { return m_animationFPS; }
    void setAnimationLoop(bool loop) { m_animationLoop = loop; }

    // Claude Generated - Atom selection and measurement
    void clearSelection();
    const QVector<int>& getSelectedAtoms() const { return m_selectedAtoms; }
    void setMeasurementMode(int mode);  // 0=None, 1=Distance, 2=Angle, 3=Dihedral
    int getMeasurementMode() const { return m_measurementMode; }
    void selectAtom(int index, bool append = false);
    SelectionManager* getSelectionManager() const { return m_selectionManager; }

    // ----- Structure editing (Explore-mode "Edit" toggle) -------------------
    /// Central mode switch: runs the old mode's exit code and the new mode's
    /// entry code (HUD hint, collision scan), then emits interactionModeChanged.
    /// Claude Generated 2026 (enum declared next to RenderingMode above).
    void setInteractionMode(InteractionMode mode);
    InteractionMode interactionMode() const { return m_mode; }

    // Claude Generated 2026 - direct coordinate editing: mark atoms/molecules, move
    // them, copy/paste, merge a file, with collision feedback. Distinct from the
    // simulation grab-force (which injects forces into a running MD/Opt).
    /// Enable/disable the Edit interaction mode (thin wrapper on setInteractionMode).
    void setEditMode(bool on);
    bool editMode() const { return m_mode == InteractionMode::Edit; }

    // ----- Molecule builder (Build mode). Claude Generated 2026 -------------
    // Click empty space: place an atom of the current element at the selection's
    // depth. Click an atom: attach a bonded atom along its free valence. Drag
    // atom -> atom: add a bond, or cycle an existing one's order 1->2->3->1.
    void setBuildMode(bool on);
    bool buildMode() const { return m_mode == InteractionMode::Build; }
    /// The element new atoms are created with (default "C").
    void setBuildElement(const QString& symbol);
    QString buildElement() const { return m_buildElement; }
    /// Attach a new atom of the current build element to @p atomIndex, placed
    /// along its free-valence direction at covalent-bond distance. Also used by
    /// the viewport context menu outside Build mode.
    void buildAttachAtom(int atomIndex);
    /// Add bond a-b (with @p newOrder, e.g. implied by the drag distance) or
    /// cycle an existing bond's order 1->2->3->1.
    void buildBond(int a, int b, int newOrder = 1);
    /// A live bond preview (drag or carry) is on screen. Claude Generated 2026.
    bool bondPreviewActive() const { return m_buildPreviewB >= 0; }
    /// Carried fragments show their final docked pose live (opt-out in the
    /// Display panel; persisted in DisplaySettings). Claude Generated 2026.
    void setDockPreviewEnabled(bool on) { m_dockPreviewEnabled = on; }
    bool dockPreviewEnabled() const { return m_dockPreviewEnabled; }
    /// Keys 1/2/3 during a preview: force that order (overrides the distance
    /// rule until the preview target changes or the drag ends).
    void setForcedBondOrder(int order);
    /// Saturate open valences with hydrogens (VSEPR placement, buildtools.h);
    /// empty @p targets = all atoms. Claude Generated 2026.
    void addHydrogens(const QVector<int>& targets = {});
    /// Total open valences in the current frame (0 when nothing is loaded).
    int openValenceCount() const;
    /// Empty the scene for building from scratch: drops trajectory, selection,
    /// overlays and NCI state but KEEPS the camera, so the first placed atom
    /// appears under the cursor. Undoable via the snapshot. Claude Generated 2026.
    void newScene();
    /// Claude Generated 2026 - Draw the unit cell of a loaded cif (see
    /// SceneController::setUnitCell); @p origin in the atoms' current frame.
    void setUnitCell(const QVector3D& origin, const QVector3D& a, const QVector3D& b,
        const QVector3D& c, int na, int nb, int nc);
    void clearUnitCell();
    void setUnitCellShown(bool on);
    /// Claude Generated 2026 - Thermal ellipsoids per atom of the current frame
    /// (empty = none), and whether to draw them at @p probability (0..1).
    void setAtomEllipsoids(const QVector<moldata::Ellipsoid>& ellipsoids);
    void setEllipsoidDisplay(bool on, double probability);
    /// Insert a library fragment as a standalone molecule next to the current
    /// structure (selected, movable). Claude Generated 2026.
    void insertFragment(const build::Fragment& fragment);
    /// Dock a substituent fragment onto @p targetAtom: rotate its Xx axis onto
    /// the docking direction, consume the sacrificial H, bond it. @p approachHint
    /// (from the carry preview) steers which H is replaced on a saturated target.
    void attachFragment(const build::Fragment& fragment, int targetAtom,
        const QVector3D& approachHint = QVector3D());
    /// Start carrying a fragment: it hangs on the mouse and follows it; nearing
    /// an unbonded atom shows the bond it will form (via the fragment's attach
    /// atom); click drops it, Esc/right-click cancels. Claude Generated 2026.
    void startFragmentCarry(const build::Fragment& fragment);
    bool fragmentCarryActive() const { return m_carryActive; }
    /// Abort the carry: the carried atoms are removed again.
    void cancelFragmentCarry();
    /// Select all atoms of the connected fragment that @p seedAtom belongs to.
    void selectFragment(int seedAtom, bool append = false);
    /// Bulk-select a list of atom indices (used by fragment/paste/merge).
    void selectAtoms(const QVector<int>& indices, bool append = false);
    /// Copy the current selection (atoms + internal bonds) into the clipboard.
    void copySelection();
    /// Paste the clipboard into the current frame (offset, selected, ready to move).
    void pasteClipboard();
    /// Delete the selected atoms (and incident bonds) from the current frame.
    void deleteSelection();
    /// Translate the moving selection along the net overlap direction until clash-free.
    void resolveClashes();
    /// True when structural edits (add/remove atoms) are allowed: a single frame and no
    /// running simulation. A live run rebuilds frame 0 from the worker's geometry, so an
    /// edit would be overwritten on the next frame -- and if it changes the atom count,
    /// updateSimulationFrame() takes the mismatch for a topology change and rebuilds the
    /// molecule: atoms past the cached frame become carbon and the bond graph is dropped.
    bool canEditStructure() const { return m_frameCount <= 1 && !m_simulationActive; }
    int getCollisionCount() const { return m_collisionAtoms.size(); }
    /// Rotate the scene (or, with @p nudge in Edit mode, translate the selection) from a
    /// WASD/QE key. Driven by MainWindow's application-level key filter (focus-independent).
    void rotateSceneByKey(int key, bool nudge);
    /// Pin the cursor at the press point during a move-drag (relative/infinite drag).
    /// Default on; togglable from the Edit menu. (Cursor warping needs X11; on Wayland
    /// it may be a no-op — the drag still works, the cursor just isn't pinned.)
    void setDragCursorLock(bool on) { m_dragCursorLock = on; }
    bool dragCursorLock() const { return m_dragCursorLock; }
    MeasurementOverlay* getMeasurementOverlay() const { return m_measurementOverlay; }

    // Claude Generated - Phase 4B: Bond editing
    BondEditor* getBondEditor() const { return m_bondEditor; }
    void setBondEditMode(int mode);  // 0=None, 1=AddBond, 2=DeleteBond, 3=ChangeBondOrder
    int getBondEditMode() const { return m_bondEditMode; }  // Claude Generated 2026

    // Claude Generated - Phase 2C: Atom data accessors for AtomListPanel
    QVector<QVector3D> getAtomPositions() const;
    QVector<QString> getAtomElements() const;
    QVector<float> getAtomCharges() const;

    QVector<Atom> getCurrentFrameAtoms() const;

    QVector<Bond> getCurrentFrameBonds() const {
        if (m_currentFrame >= 0 && m_currentFrame < m_trajectoryBonds.size())
            return m_trajectoryBonds[m_currentFrame];
        return {};
    }

    // Claude Generated 2026 - External-edit entry points for structure sync
    // (atom table / text editor). Both mutate the current frame, update the scene
    // bounds-preservingly (no camera jump), and emit moleculeUpdated().
    /** @brief Set one atom's element + position in the current frame (table edit). */
    void setAtomInCurrentFrame(int index, const QString& element, const QVector3D& position);
    /** @brief Replace the whole current-frame geometry from parsed atoms (text
     *  "Apply"). Single-frame structures only (canEditStructure); re-detects bonds.
     *  Returns false if rejected (multi-frame or empty). */
    bool applyStructureFromAtoms(const QVector<Atom>& atoms);

    /** @brief Rotate a set of atoms about its own centroid, then move it.
     *
     *  Rotation first, translation second, both in one snapshot: placing a guest
     *  in a cavity is one gesture, not two, and splitting it would put a
     *  half-placed pose in the undo stack. @p rotationDegrees == 0 or a null axis
     *  skips the rotation. Distances in Angstrom, model space.
     *
     *  Refuses on a trajectory and while a simulation runs, and says why in
     *  @p error. During a run the viewer rebuilds the frame from the worker's
     *  geometry, so a moved atom would be overwritten at the next frame -- that is
     *  what the injected forces are for: during a run you pull, outside one you
     *  set. Claude Generated 2026. */
    bool transformAtoms(const QVector<int>& indices, const QVector3D& translation,
                        const QVector3D& rotationAxis, double rotationDegrees,
                        QString* error = nullptr);

    /**
     * @brief Update atom positions for live simulation. When dynamic bonds are enabled, the bond
     * graph is re-detected from the new geometry each frame so bond breaking/formation in MD/Opt
     * reactions is reflected by the drawn bonds.
     */
    void updateSimulationFrame(SimulationFramePtr frame);

    /**
     * @brief Claude Generated 2026 - P3 frame coalescing (docs/WP-performance.md).
     * Entry point for SimulationWorker::frameReady instead of updateSimulationFrame
     * directly: the worker can post frames faster than the GUI can process them
     * (rendering happens on the GUI thread since the QQuickWidget viewer switch), so
     * queuing every frame works through a growing backlog one by one. This stores
     * only the latest frame and schedules exactly one processing pass at a time;
     * frames superseded before that pass runs are dropped, never rendered stale.
     */
    void onWorkerFrameReady(SimulationFramePtr frame);

    /** @brief Enable/disable per-frame bond re-detection during live MD/Opt (default on).
     *  Claude Generated 2026 - shows bond breaking/formation in reactions. */
    void setDynamicBonds(bool on) { m_dynamicBonds = on; }
    bool dynamicBonds() const { return m_dynamicBonds; }

    /**
     * @brief Enable/disable bulk picking. Quick3D picking is ray-based (always available),
     * so this is a no-op kept for API compatibility.
     */
    void setPickingActive(bool active);

    // Claude Generated - Focus & Zoom commands
    void centerOnAtom(int atomIndex);
    void zoomToSelection(const QVector<int>& atomIndices);
    void fitAllInView();
    void getSelectedBounds(QVector3D& center, float& radius);  // Helper for focus commands

    // Claude Generated 2026 - Reproducible view presets (camera + display).
    ViewPreset currentViewPreset(ZoomMode zoomMode = ZoomMode::Absolute) const;
    void applyViewPreset(const ViewPreset& preset);  // camera only (UX stage 3)
    /// Claude Generated 2026 - Looks (look.h): the appearance only, never a quick toggle.
    Look currentLook() const;
    void applyLook(const Look& look);
    /** The viewer's complete live display state. The viewer is the single source
     *  of truth for these fields; UI panels sync FROM this, never the other way.
     *  Claude Generated 2026. */
    DisplaySettings currentDisplaySettings() const;
    /** Apply a full display-state struct (startup defaults, Reset, presets).
     *  Calculated NCI sources (>= 2) need an analysis run, so they are applied
     *  only with allowComputedNciSource = true (view presets); otherwise the
     *  overlay falls back to off. Claude Generated 2026. */
    void applyDisplaySettings(const DisplaySettings& s, bool allowComputedNciSource = false);
    /// Set only the camera rotation (Quick orientation buttons).
    void setCameraOrientation(const QQuaternion& rotation);

    /// Claude Generated 2026 - Show the current scene in an OpenXR headset (or stop doing so).
    /// Returns false if the session could not be created. No-op without QURCUMA_HAS_XR.
    bool setVrActive(bool on);
    bool vrActive() const { return m_vr != nullptr; }
    void setVrStartDirectory(const QString& dir);  // file browser root in the headset
    void setVrMethod(const QString& key);          // method key shown on the headset panel
    void setVrTemperature(double kelvin);          // thermostat target shown on the headset panel
    void setVrSystemTemperature(double kelvin);    // instantaneous MD temperature (0 = none)
    void setVrTemperatureRange(double minimum, double maximum);  // range of the headset temperature slider
    void setVrSimulationStatus(bool paused, const QString& message, bool aborted = false);  // run paused / last run's end line
    void setVrSimulationMode(const QString& mode);  // "md" / "opt" while a run is active, else empty
    void setVrStructure(const QString& fileName, const QString& title);  // structure named on the headset panel
    /// Headset sky box panorama and 3D scene; @p sceneScale = cm per scene unit (100 = metres).
    void setVrSurroundings(const QString& panoramaPath, const QString& scenePath, double sceneScale);
    /// Headset input: tracked hands (pinch) instead of controllers (ray + trigger). Claude Generated 2026.
    void setVrHandInput(bool on);
    bool vrHandInput() const { return m_vrHandInput; }
    /// Headset comfort (Claude Generated 2026): walking speed 0 slow / 1 normal / 2 fast and text
    /// size 0 normal / 1 large / 2 extra large; kept for the next session when none runs.
    void setVrWalkSpeedLevel(int level);
    int vrWalkSpeedLevel() const { return m_vrWalkSpeedLevel; }
    void setVrTextSizeLevel(int level);
    int vrTextSizeLevel() const { return m_vrTextSizeLevel; }
    /// Language of the headset panels ("en", "de"; VrTranslation); kept for the next session. Claude Generated 2026.
    void setVrLanguage(const QString& code);
    QString vrLanguage() const { return m_vrLanguage; }
    /// Open the guided tutorial in the headset; false without a VR session. Claude Generated 2026.
    bool startVrTutorial();
    void updateVrStatus();  // refresh the in-headset panel text (no-op without a session)

signals:
    void vrActiveChanged(bool active);
    /// The headset input mode changed (desktop menu or the headset's View panel).
    void vrHandInputChanged(bool on);
    /// Headset comfort levels changed (desktop menu or the headset's View panel).
    void vrWalkSpeedLevelChanged(int level);
    void vrTextSizeLevelChanged(int level);
    /// Headset language changed (desktop menu or the headset's View panel).
    void vrLanguageChanged(const QString& code);
    /// Headset panel asked for a simulation action ("simStartMD", "simStartOpt", "simStop", "simPause",
    /// "simTempUp", "simTempDown"); MainWindow owns the simulation and carries it out.
    void vrSimulationCommand(const QString& name);
    /// Structure file picked in the headset file browser.
    void vrFileRequested(const QString& path);
    void frameChanged(int frameIndex);
    void trajectoryLoaded(int frameCount);
    void selectionChanged(const QVector<int>& selectedAtoms);

    void moleculeUpdated(const QVector<MoleculeViewer::Atom>& atoms,
        const QVector<MoleculeViewer::Bond>& bonds);

    /// Claude Generated 2026 - New NCI contact list for the current frame.
    void nciResultChanged(const nci::Result& result);

    /// Claude Generated 2026 - The set of bead types changed (structure loaded or
    /// edited), so a type-colour selector has to be rebuilt.
    void beadTypesChanged();

    /// Claude Generated 2026 - The interaction colour palette changed.
    void nciPaletteChanged();

    /// Claude Generated 2026 - The fragment decomposition changed (structure loaded
    /// or bonds edited), so a fragment selector has to be rebuilt.
    void fragmentsChanged();

    /// Grab force of @p source (kMouseGrabSource, or a VR hand: VrSession grab sources); several
    /// sources act at once. Claude Generated 2026 (multi-grab).
    void atomForceRequested(int source, int atomIndex, QVector3D force, double alpha, int maxShells);
    void atomGrabReleased(int source);
    /// Claude Generated (Dec 2026) - Ctrl+Alt+click (or Alt+click) on an atom / a bond: toggle holding it.
    void holdAtomToggleRequested(int atom);
    void holdBondToggleRequested(int atom1, int atom2);
    /// Claude Generated (Dec 2026) - with Alt held, what the hold gesture would hit (-1 = nothing).
    void holdHoverChanged(int atom, int bondAtom1, int bondAtom2);
    void grabStatusChanged(QString message);

    // Claude Generated 2026 - Display-dock sync: emitted when these change via any
    // path (bar combo, dock, shortcut) so the other UI follows. + a request to
    // surface the Display dock (the bar's "Display" button).
    void renderingModeChanged(MoleculeViewer::RenderingMode mode);
    void colorSchemeChanged(MoleculeViewer::ColorScheme scheme);
    void chargeSourceChanged(MoleculeViewer::ChargeSource source);  // Claude Generated 2026
    void chargeStatusChanged(const QString& text);                  // Claude Generated 2026
    /// Claude Generated 2026 - NCI overlay source changed via any path (panel,
    /// dock, menu, shortcut) so every UI mirror follows.
    void nciSourceChanged(int source);
    /// Claude Generated 2026 - The bar's NCI button asks the host to toggle the
    /// overlay (MainWindow owns the last-source memory and the analysis paths).
    void nciToggleRequested();
    /// Claude Generated 2026 - Atom-label mode changed (panel combo or Display
    /// menu), so the other UI mirror follows. Value = int(AtomLabel).
    void atomLabelModeChanged(int mode);
    /// Claude Generated 2026 - Hydrogen display changed. Value = int(HydrogenDisplay).
    void hydrogenDisplayChanged(int mode);
    /// Claude Generated 2026 - The set of hidden molecule kinds changed.
    void hiddenMoleculeKindsChanged();
    /// Claude Generated 2026 - A look was applied (DisplayPanel re-syncs).
    void lookApplied(const QString& name);
    /// Claude Generated 2026 - NCI detection options changed (panel, menu or a
    /// display-settings apply), so every UI mirror follows.
    void nciOptionsChanged(const nci::Options& options);
    /// Claude Generated 2026 - Right-click (no drag) on the viewport asks the
    /// host for the shared context menu. atomIndex = picked atom or -1.
    void contextMenuRequested(const QPoint& globalPos, int atomIndex);
    /// Claude Generated 2026 - Trajectory playback started/stopped (drives the
    /// play/pause toggle button's icon).
    void animationStateChanged(bool running);
    void measurementModeChanged(int mode);  // 0=off,1=distance,2=angle,3=dihedral
    /// Claude Generated 2026 - Bond-edit sub-mode changed (0=off,1=add,2=delete,
    /// 3=cycle order); lets the Display panel combo follow external mode switches.
    void bondEditModeChanged(int mode);
    /// Claude Generated 2026 - The exclusive interaction mode changed (None/Edit/
    /// Measure/BondEdit/Build); drives mode-conditional UI like the build strip.
    void interactionModeChanged(MoleculeViewer::InteractionMode mode);
    /// Claude Generated 2026 - The builder's current element changed (hotkey or
    /// picker); keeps the element strip and HUD in sync.
    void buildElementChanged(const QString& symbol);
    /// Claude Generated 2026 - The bar's "Relax" button asks the host to run
    /// a bounded geometry optimization (MainWindow owns the worker lifecycle).
    void cleanupRequested();
    /// Claude Generated 2026 - The bar's "New" button asks the host to start an
    /// empty scene (MainWindow owns the confirmation + snapshot bookkeeping).
    void newSceneRequested();

    /// Claude Generated 2026 - Build strip "Fill": the MainWindow opens the
    /// fill-container dialog and appends the packed copies.
    void fillContainerRequested();
    // Claude Generated 2026 - Structure editing.
    void editModeChanged(bool on);
    void collisionCountChanged(int count);  // clashing atoms in the current frame
    // Emitted just BEFORE a structural edit (move/paste/merge/delete) so a listener
    // can snapshot the pre-edit geometry for undo (restore via the Snapshots tab).
    void editSnapshotRequested(const QString& label);
    // Claude Generated 2026 - confinement-wall boundary violations for the
    // current frame. Emitted when the count changes; 0 = all atoms inside.
    void wallViolationChanged(int count);
    // Claude Generated 2026 - emitted after applyViewPreset() so the DisplayPanel
    // can re-sync its controls without the dock being raised.
    void viewPresetApplied();

    // Claude Generated 2026 - emitted after an image was successfully exported
    // (exportImageDialog / quickExportImage), so the image-gallery dock can list
    // it for batch trimming.
    void imageExported(const QString& path);

    // Claude Generated 2026 - the viewer-bar "Photo" button asks the host to run a
    // quick export (the host supplies the working dir + operator settings).
    void quickExportRequested();

public slots:
    void setSimulationActive(bool on);
    bool simulationActive() const { return m_simulationActive; }  // for the WASD/QE key filter
    void setGrabStrength(double s) { m_grabStrength = s; }
    void setGrabAlpha(double a) { m_grabAlpha = a; }
    void setGrabMaxShells(int n) { m_grabMaxShells = n; }

    /** Kept for API compatibility (Quick3D ray picking always works). */
    void ensurePickersForGrab();

    // Claude Generated - User-controlled viewer appearance.
    void setBackgroundColor(const QColor& color);
    QColor getBackgroundColor() const { return m_backgroundColor; }
    void setCornerLightEnabled(int index, bool on);
    bool isCornerLightEnabled(int index) const;

    /** Opt-in: visualize the injected grab force as arrows (grabbed atom + the
     *  shell-distributed neighbour forces the integrator actually applies). */
    void setForceVectorsVisible(bool on);
    bool getForceVectorsVisible() const { return m_forceVectorsVisible; }

    /** Confinement-wall overlay driven by the Simulation config (curcuma harmonic
     *  walls). @p on enables it; @p type is 0=none,1=spheric,2=rect. The box is
     *  drawn in intrinsic atom coordinates and rotates with the molecule. The
     *  Display-panel toggle (setWallVisibleOverride) can hide it independently. */
    void setConfinementBox(bool on, int type, const QVector3D& min,
                           const QVector3D& max, float radius);
    /** Independent show/hide for the wall wireframe (Display panel checkbox). */
    void setWallVisibleOverride(bool on);
    /** Wireframe transparency 0..1 (Display panel slider). */
    void setWallOpacity(qreal opacity);
    bool isWallVisible() const { return m_wallEnabled && m_wallVisibleOverride; }
    bool getWallVisibleOverride() const { return m_wallVisibleOverride; }
    qreal getWallOpacity() const;
    /** Count of current-frame atoms outside the configured wall region. */
    int getWallViolationCount() const { return m_wallViolationCount; }
    /** Enable/disable the iso-potential shell overlay (Display panel checkbox). */
    void setWallPotentialViz(bool enabled);
    bool getPotVizEnabled() const { return m_potVizEnabled; }
    /** Update the potential parameters driving the shell distances; rebuilds
     *  the shells (and arrows if enabled) when viz is active. */
    /// @param potential 0 = harmonic, 1 = logfermi, 2 = periodic (no potential:
    ///        the iso-potential shells and force arrows are hidden for it).
    void setWallPotentialParams(int potential, double wallTemp, float wallBeta);
    /** Enable/disable the wall force vector field and set its resolution. */
    void setWallVectorField(bool enabled, int resolution);
    bool getPotArrowsEnabled() const { return m_potArrowsEnabled; }
    int  getPotArrowResolution() const { return m_potArrowResolution; }

    // Claude Generated 2026 - Non-covalent interaction (NCI) overlay.
    /** Overlay source: 0 = off, 1 = geometry, 2 = GFN-FF parameters,
     *  3 = population analysis. Geometry recomputes per frame; the two calculated
     *  sources are pushed in from the analysis worker via setNciResult(). */
    void setNciSource(int source);
    int getNciSource() const { return m_nciSource; }
    /** Detection thresholds and type filters (Display panel). */
    void setNciOptions(const nci::Options& options);
    const nci::Options& getNciOptions() const { return m_nciOptions; }
    /** Show the interaction distance at the midpoint of each contact. */
    void setNciLabelsVisible(bool on);
    bool getNciLabelsVisible() const { return m_nciLabelsVisible; }
    /** Live-during-MD flag. Stored here so currentDisplaySettings() captures it;
     *  MainWindow forwards it to the simulation worker. Claude Generated 2026. */
    void setNciLiveMd(bool on) { m_nciLiveMd = on; }
    bool getNciLiveMd() const { return m_nciLiveMd; }
    /** Attach the shared NCI source menu to the bar button's dropdown arrow.
     *  The menu is owned by MainWindow (it also feeds the View menu), so all
     *  entry points stay one action set. Claude Generated 2026. */
    void setNciQuickMenu(QMenu* menu);
    /// Claude Generated 2026 - Quick-access buttons of the viewer bar, fed with the host's
    /// shared actions/menus so bar, menu bar, context menu and palette stay in sync:
    /// hydrogen-bond toggle, hydrogen display, render style and the Look dropdown.
    void setQuickAccess(QAction* hbondToggle, QMenu* hydrogenMenu, QMenu* moleculesMenu,
        QMenu* styleMenu, QMenu* lookMenu);
    /** Adopt a calculated result (GFN-FF / population) and draw it. */
    void setNciResult(const nci::Result& result);
    const nci::Result& getNciResult() const { return m_nciResult; }
    /** Claude Generated 2026 - Wavefunction isosurfaces, forwarded to SceneController (meshes in
     *  model-local Angstrom, layout of SurfaceGeometry; A = positive lobe or density, B = negative). */
    void setIsosurfaces(const QByteArray& verticesA, const QByteArray& indicesA, const QVector3D& minA,
        const QVector3D& maxA, const QByteArray& verticesB, const QByteArray& indicesB,
        const QVector3D& minB, const QVector3D& maxB);
    void clearIsosurfaces();
    void setIsosurfacesShown(bool on);
    void setIsosurfaceStyle(const QColor& a, const QColor& b, float opacity);
    /** Per-atom charges from a calculation, feeding the "By Charge" colour scheme. */
    void setAtomCharges(const QVector<float>& charges);
    /** Overlay colour of one interaction class (see nci::paletteEntries()). */
    void setNciKindColor(int paletteKey, const QColor& color);
    QColor getNciKindColor(int paletteKey) const;
    /** Drop all overrides and go back to the default palette. */
    void resetNciKindColors();
    const nci::Palette& getNciPalette() const { return m_nciPalette; }
    void setNciPalette(const nci::Palette& palette);

    // Claude Generated 2026 - Coarse-grained bead types (VTF). The type list comes
    // from the loaded structure, so the UI can offer exactly the types present.
    /** Distinct bead type labels with their bead counts; empty for all-atom structures. */
    QVector<QPair<QString, int>> getBeadTypes() const;
    /** Colour the "By Type" scheme currently draws this type with. */
    QColor getBeadTypeColor(const QString& type) const;
    /** Override the colour of one bead type; an invalid colour restores the automatic one. */
    void setBeadTypeColor(const QString& type, const QColor& color);
    /** Drop all overrides and go back to the derived colours. */
    void resetBeadTypeColors();
    /** Only the user-set overrides, for persisting them. */
    QHash<QString, QColor> getBeadTypeColors() const;
    void setBeadTypeColors(const QHash<QString, QColor>& colors);

    // Claude Generated 2026 - Fragment tinting, for host-guest systems: every
    // connected component of the bond graph gets a colour shift so guest molecules
    // stand out against the host without losing element identity.
    /** Fragments of the current structure as (formula, atom count), largest first. */
    QVector<QPair<QString, int>> getFragments() const;
    void setFragmentTint(bool on, float strength);
    bool getFragmentTint() const { return m_fragmentTint; }
    float getFragmentTintStrength() const { return m_fragmentTintStrength; }
    /** Tint colour of a fragment; invalid for fragment 0 (the untinted reference). */
    QColor getFragmentColor(int fragment) const;
    /** Set a fragment's hue; an invalid colour restores the automatic one. */
    void setFragmentColor(int fragment, const QColor& color);
    /** Whether this fragment carries a picked hue rather than the automatic one. */
    bool hasFragmentColorOverride(int fragment) const;
    /** Draw scale of the non-reference fragments (1.0 = unchanged). */
    void setFragmentScale(float scale);
    float getFragmentScale() const { return m_fragmentScale; }
    /** Effective scale of one fragment (override, else the global value). */
    float getFragmentScaleFor(int fragment) const;
    /** A scale <= 0 clears the override for that fragment. */
    void setFragmentScaleOverride(int fragment, float scale);
    /** Tint strength of one fragment; a negative value clears its override. */
    float getFragmentTintStrengthFor(int fragment) const;
    void setFragmentTintStrengthOverride(int fragment, float strength);
    /** Clear every per-fragment override (colour, tint strength, size). */
    void resetFragmentOverrides();

public:
    void clearScenePublic();  // Public wrapper for file loading

private slots:
    void onAutoSaveTimer();  // Claude Generated - Phase 4B - Auto-save XYZ with debouncing
    void onStructureChanged();  // Claude Generated - Phase 4B - Handle bond editor changes
    void onAnimationTick();  // Claude Generated - Timer callback for animation

private:
    void setupViewer();         // Build the QQuickWidget (or native view) + SceneController
    void setupControlPanel();   // Claude Generated - Integrated control panel (top bar)
    QFrame* createSeparator();  // Helper to create vertical separator in panel

    // Assemble reproducibility/authorship metadata from the current view + operator
    // settings. Shared by exportImageDialog and quickExportImage. Claude Generated 2026.
    ImageMetadata buildImageMetadata(Settings* settings, const QString& presetName);

    // Push the current frame's atoms/bonds into the SceneController.
    // resetCamera=false keeps the camera for in-place rebuilds (refresh).
    void syncSceneToController(int frameIndex, bool resetCamera, bool fullRebuild,
        bool keepView = false);
    void applyAppearanceToController();  // mirror appearance/effect state into the scene
    void updateFramePositions(int frameIndex);  // fast position-only update (animation)

    void clearScene();          // Private implementation
    void refreshVisualization();// Refresh without camera reset

    // Element data helpers (kept for getCurrentFrame* and bond detection).
    float getCovalentRadius(const QString& element);
    QVector<Bond> detectBonds(const QVector<Atom>& atoms);
    // Claude Generated 2026 - per-frame bond re-detection with hysteresis (form tighter than break)
    // so thermally vibrating bonds near the cutoff don't flicker on/off every frame.
    QVector<Bond> detectBondsHysteresis(const QVector<Atom>& atoms, const QVector<Bond>& previous);

    void setDefaultView();
    QVector3D modelToWorld(const QVector3D& localPos) const;

    // Force-vector overlay (opt-in)
    void buildForceAdjacency();
    void updateForceVectors();  // recompute arrows from the current grab force

    // Measurement overlay (M2): recompute lines + value from the selected atoms.
    // Claude Generated 2026 - frameIndex = the frame on screen; -1 means m_currentFrame.
    // The live MD/Opt path passes 0, the frame it writes into.
    void updateMeasurement(int frameIndex = -1);
    // Bond editing via an atom pair (M2): add/delete/cycle the bond between a and b.
    void performBondEdit(int a, int b);

    // Mouse interaction (drives the SceneController transform).
    int pickAtomAtScreenPos(const QPoint &screenPos, int excludeIndex = -1) const;
    QVector3D computeGrabForce(const QPoint &mousePos, int atomIndex) const;
    void handleMouseRotation(const QPoint& currentPos);
    // Claude Generated 2026 - apply an incremental model rotation (degrees about the
    // view's horizontal/vertical/roll axes); shared by mouse drag and keyboard rotation.
    void applyModelRotation(float horizDeg, float vertDeg, float rollDeg = 0.0f);
    void handleMousePan(const QPoint& currentPos);
    void handleMouseZoom(int delta);
    void setViewportCursor(Qt::CursorShape shape);  // Claude Generated 2026
    void unloadQmlScene();                          // Claude Generated 2026

    // --- Qt Quick 3D backing ---
    // Claude Generated 2026 - m_quickWindow is the QQuickWindow that receives the
    // input events (QQuickWidget's offscreen window, or the native QQuickView when
    // QURCUMA_NATIVE_VIEWPORT=1); m_container is the widget in the layout (the
    // QQuickWidget itself, or the window container). m_quickWidget is null on the
    // native route.
    QQuickWindow* m_quickWindow = nullptr;
    QQuickWidget* m_quickWidget = nullptr;
    QWidget* m_container = nullptr;
    SceneController* m_scene = nullptr;
    VrSession* m_vr = nullptr;  // non-null while a headset session runs
    QString m_vrStartDir;       // file browser root handed to the next session
    double m_vrTemperature = 0.0;
    double m_vrSystemTemperature = 0.0;
    double m_vrTemperatureMin = 1.0;
    double m_vrTemperatureMax = 1000.0;
    QString m_vrMethod;
    bool m_vrSimPaused = false;
    QString m_vrSimMessage;     // "Finished: ..." / "Aborted: ..." of the last run, for the headset
    bool m_vrSimAborted = false;  // that run was aborted (the message is translated, no prefix test)
    QString m_vrSimMode;        // "md" / "opt" while a run is active
    QString m_vrStructureFile;  // file name and molecule name of the structure shown
    QString m_vrStructureTitle;
    QString m_vrPanorama;       // sky box panorama file of the headset scene (empty = colour)
    QString m_vrSurroundings;   // 3D scene file around the headset user (empty = none)
    double m_vrSurroundingsScale = 100.0;  // cm per unit of that file (100 = metres)
    bool m_vrHandInput = false;            // headset input: hands (pinch) instead of controllers
    int m_vrWalkSpeedLevel = 1;            // headset walking speed: 0 slow, 1 normal, 2 fast
    int m_vrTextSizeLevel = 0;             // headset text size: 0 normal, 1 large, 2 extra large
    QString m_vrLanguage = QStringLiteral("en");  // headset panel language (VrTranslation code)
    QWidget* m_controlPanel = nullptr;

    // Claude Generated - Frame control widgets (shown/hidden based on frame count)
    QWidget *m_frameControlWidget = nullptr;
    QWidget *m_playbackWidget = nullptr;  // play/pause/fps/loop — only for multi-frame files
    QSlider *m_frameSlider = nullptr;
    QLabel *m_frameLabel = nullptr;
    QSpinBox *m_frameJumpBox = nullptr;

    // 4 screen-fixed corner lights (state mirrored into the scene controller).
    bool m_cornerLightEnabled[4] = {true, true, false, false};
    QColor m_backgroundColor{32, 36, 44};

    // Claude Generated 2026 - viewer-bar "Photo" quick-export options (transparent
    // toggle + background colour preset). m_photoBgColor invalid = use scene colour.
    bool m_photoTransparent = true;
    QColor m_photoBgColor;

    QVector3D m_moleculeCenter;
    float m_moleculeRadius = 10.0f;

    // Frame navigation state
    int m_frameCount = 1;
    int m_currentFrame = 0;
    QVector<QVector<Atom>> m_trajectoryAtoms;
    QVector<QVector<Bond>> m_trajectoryBonds;

    // Claude Generated - Visual settings state
    RenderingMode m_renderingMode = RenderingMode::BallAndStick;
    ColorScheme m_colorScheme = ColorScheme::CPK;
    ChargeSource m_chargeSource = ChargeSource::Eeq;  // Claude Generated 2026
    QString m_chargeStatus;                            // Claude Generated 2026
    MaterialMode m_materialMode = MaterialMode::Phong;
    float m_glowIntensity = 1.0f;
    float m_atomTransparency = 1.0f;
    float m_atomShininess = 80.0f;
    float m_atomScaleFactor = 1.0f;
    float m_bondThickness = 0.15f;
    bool m_fogEnabled = false;
    float m_fogIntensity = 0.7f;
    float m_fogDistance = 0.2f;
    bool m_ssaoEnabled = true;
    float m_ssaoIntensity = 1.0f;
    float m_ssaoRadius = 0.05f;
    float m_ssaoBias = 0.025f;
    bool m_bloomEnabled = true;
    float m_bloomThreshold = 0.8f;
    float m_bloomIntensity = 1.0f;
    bool m_hdrEnabled = true;
    float m_exposure = 1.0f;

    // Claude Generated - Animation state
    QTimer *m_animationTimer = nullptr;
    bool m_isAnimating = false;
    int m_animationFPS = 10;
    bool m_animationLoop = true;

    // Claude Generated - Selection and measurement state
    QVector<int> m_selectedAtoms;
    int m_measurementMode = 0;

    // Claude Generated 2026 - Structure editing state
    InteractionMode m_mode = InteractionMode::None;
    // Molecule builder state (Build mode). Claude Generated 2026.
    QString m_buildElement = QStringLiteral("C");
    QElapsedTimer m_buildSnapshotTimer;  // coalesces undo snapshots (5 s window)
    int m_buildDragFrom = -1;            // atom under the press starting a bond/move drag
    QVector3D m_buildDragStartPos;       // its pre-drag position (restored on bond)
    bool m_buildDragMoved = false;       // the drag has displaced it live
    bool m_buildNavDrag = false;         // Ctrl+drag: pure navigation, no build action
    bool m_buildPressConsumed = false;   // press already acted (carry drop): swallow the release
    bool m_spaceNavHeld = false;         // Space held: navigation override like Ctrl
    int m_buildForcedOrder = 0;          // 1..3 = keys override the distance-implied order
    bool m_dockPreviewEnabled = true;    // live docked pose while carrying (opt-out)
    int m_dockPreviewH = -1;             // sticky sacrificial-H choice of the active preview
    QQuaternion m_carryRot;              // orientation the carried fragment currently shows
    int m_buildPreviewA = -1;            // endpoints of the live preview bond drawn
    int m_buildPreviewB = -1;            // while dragging over a target (-1 = none)
    /// Remove the temporary preview bond (drag left the target / drag ended).
    void clearBuildBondPreview();
    /// Nearest atom within bond-forming distance of @p from that it is not yet
    /// bonded to (the live preview bond does not count as bonded); -1 = none.
    /// @p exclude: additional atoms to skip (the rest of a carried fragment).
    int nearestBondableAtom(int from, const QVector<int>& exclude = {}) const;
    /// Remove one atom + its bonds, shifting higher indices down. No snapshot,
    /// no notifications — callers batch removals and run the canon themselves.
    void removeAtomAt(int index);
    /// Where a new substituent docks on @p target: a bare atom docks along the
    /// approach itself (any side is fine — following the mouse); a partially
    /// bonded one along its free valence; a saturated one along the sacrificial
    /// H closest to @p preferredDir (reported via @p sacrificialH). @p preferH
    /// gets a scoring bonus so the preview tracks the mouse without flipping on
    /// near-ties. Claude Generated 2026.
    QVector3D dockDirection(int target, const QVector3D& preferredDir, int* sacrificialH,
        int preferH = -1) const;
    /// Docking rotation: align the fragment's Xx axis @p dirF onto -@p dirT,
    /// then pick the roll about the bond axis that keeps the fragment atoms
    /// (given as offsets relative to the attach atom) farthest from the scene.
    QQuaternion dockRotation(const QVector3D& dirF, const QVector3D& dirT,
        const QVector3D& anchor, const QVector<QVector3D>& offsets,
        const QVector<int>& ignoreSceneAtoms) const;
    // Fragment carry state (startFragmentCarry). Claude Generated 2026.
    bool m_carryActive = false;
    QVector<int> m_carryAtoms;   // global indices of the carried atoms
    int m_carryAttach = -1;      // global index of the fragment's attach atom (-1 none)
    // Points into the static fragmentLibrary() (stable storage) so Shift+drop
    // can immediately pick up a fresh copy (serial placement).
    const build::Fragment* m_carryFragment = nullptr;
    // Library-pose geometry captured at pick-up, so the live pose (cursor-follow
    // vs docked preview) is always computed fresh from it - no cumulative drift.
    QVector<QVector3D> m_carryOffsets;  // per carried atom, relative to the attach atom (or centroid)
    QVector3D m_carryDirF;              // attach->Xx bond direction in library pose (zero = none)
    int m_carryXxSlot = -1;             // slot of the Xx within the carried set (-1 = none)
    void updateFragmentCarry(const QPoint& pos);  // follow the mouse + bond intent
    /// Commit at the current position; keepCarrying = Shift held: drop a copy
    /// and immediately carry the next one (serial placement).
    void dropFragmentCarry(bool keepCarrying = false);
    /// Push the current frame's bond list to the renderer (bonds only, no camera).
    void pushBondsToScene();
    /// Append one atom (optionally bonded to @p bondTo) with full notifications.
    int addAtomAt(const QVector3D& modelPos, const QString& element, int bondTo = -1);
    /// Place an atom of the current element under the cursor (click on empty space).
    void placeAtomAtScreen(const QPoint& pos);
    /// -(sum of unit bond vectors): where a new substituent has the most room.
    QVector3D freeValenceDirection(int atomIndex) const;
    /// Coalesced undo snapshot: at most one per 5 s window (rapid repeated edits
    /// like atom placement or nudging become one Snapshots entry).
    void requestCoalescedSnapshot(const QString& label);
    void requestBuildSnapshot();  // = requestCoalescedSnapshot("Before build edits")
    void updateBuildHint();
    bool m_movingSelection = false;       // a drag-move of the selection is in progress
    bool m_moveSnapshotTaken = false;     // pre-move undo snapshot taken for this drag
    bool m_emptyPressPending = false;     // left-press on empty space (clears on release)
    bool m_rubberBanding = false;         // box-select drag in progress
    bool m_holdPressConsumed = false;     // Claude Generated (Dec 2026): the press was a hold toggle
    int m_holdHoverAtom = -1, m_holdHoverB1 = -1, m_holdHoverB2 = -1; // last holdHoverChanged()
    /// Claude Generated (Dec 2026) - the hold gesture: Ctrl+Alt+click; plain Alt+click where the window
    /// manager lets it through (KWin with "Alt" as window-action key moves the window instead).
    static bool isHoldGesture(Qt::KeyboardModifiers m)
    {
        return (m & Qt::AltModifier) && !(m & (Qt::ShiftModifier | Qt::MetaModifier));
    }
    void updateHoldHover(const QPoint& pos, Qt::KeyboardModifiers mods);
    QPoint m_rubberStart;                 // box-select anchor (viewport pixels)
    bool m_dragCursorLock = true;         // pin cursor at press point during move-drag
    QPoint m_dragAnchorGlobal;            // global cursor pos to warp back to (cursor lock)
    QVector3D m_moveRefLocal;             // selection centroid (intrinsic) for drag depth scale
    QVector<int> m_collisionAtoms;        // clashing atoms in the current frame
    QVector<Atom> m_clipboardAtoms;       // copy/paste buffer
    QVector<Bond> m_clipboardBonds;       // bonds internal to the clipboard (re-indexed)
    static constexpr float kClashFactor = 0.6f;  // clash if dist < factor * (vdw_i + vdw_j)
    static constexpr float kNudgeStep = 0.1f;    // arrow-key nudge (Angstrom)
    // Claude Generated 2026 - Build mode uses a larger click-vs-drag threshold:
    // with 3 px, normal click jitter cancelled the placement and produced a tiny
    // rotation instead ("rotates instead of adding").
    static constexpr int kBuildDragThresholdPx = 8;
    // Bond-intent distance while dragging: preview/create a bond when the pulled
    // atom comes within factor * (rcov_a + rcov_b) of an unbonded atom. Slightly
    // above the 1.25 the automatic bond detection uses, so the intent shows a
    // touch before the detector would consider it a bond.
    static constexpr float kBuildBondFormFactor = 1.35f;
    // Helpers
    QVector3D selectionCentroidLocal() const;     // mean position of selected atoms (current frame)
    void computeCollisions();                      // recolour clashes + emit collisionCountChanged
    void moveSelection(const QVector3D& modelDelta); // translate selected atoms, redraw, recheck
    void finalizeEdit();                           // re-detect bonds + recompute collisions after a move/edit

    SelectionManager *m_selectionManager = nullptr;
    MeasurementOverlay *m_measurementOverlay = nullptr;  // nullptr until Quick3D port (M2)
    BondEditor *m_bondEditor = nullptr;
    int m_bondEditMode = 0;
    PerformanceOptimizer *m_perfOpt = nullptr;

    // Claude Generated - Phase 4B: Auto-save system
    QString m_currentFilePath;
    QTimer *m_autoSaveTimer = nullptr;
    QTimer *m_reactFlashTimer = nullptr;  // Claude Generated 2026 - clears the reaction-event flash
    bool m_autoSaveEnabled = true;
    bool m_hasUnsavedChanges = false;

    bool m_moleculeDirty = false;
    bool m_dynamicBonds = true;  // Claude Generated 2026 - re-detect bonds each live frame (reactions)
    int m_ffTopologyVersion = -1; // Claude Generated 2026 - force-field topology version last adopted (reactive runs)

    // Claude Generated 2026 - P3 frame coalescing state (see onWorkerFrameReady).
    SimulationFramePtr m_pendingFrame;
    bool m_frameUpdateScheduled = false;

    // Claude Generated 2026 - GUI-thread probe for a slow live display (docs/WP-performance.md P0).
    // Once per second, while frames arrive, one `gui viewer` line goes to remote.log: frames in
    // against passes done (the difference was coalesced), time in updateSimulationFrame, and how
    // late a 10 ms heartbeat fires in the GUI event loop (that includes drawing the scene).
    void probeBeat();
    QTimer* m_probeBeat = nullptr;
    QElapsedTimer m_probeLast, m_probeWindow, m_probeLastFrame;
    qint64 m_probeUpdateNs = 0, m_probeUpdateMaxNs = 0, m_probeLateNs = 0, m_probeLateMaxNs = 0;
    int m_probeFramesIn = 0, m_probeUpdates = 0, m_probeBeats = 0;
    QElapsedTimer m_probePassClock;  // spacing of the passes that update the scene
    qint64 m_probeBondNs = 0, m_probeSyncNs = 0;  // where updateSimulationFrame spends its time
    double m_probeGapMaxMs = 0;

    // Claude Generated 2026 - P0 GUI-side timing state (see setPerformanceAnalysis).
    bool m_perfAnalysis = false;
    int m_perfInterval = 100;
    int m_perfFrameCount = 0;
    qint64 m_perfBondTotalUs = 0;
    qint64 m_perfBondMaxUs = 0;
    qint64 m_perfRebuildTotalUs = 0;
    qint64 m_perfRebuildMaxUs = 0;
    QElapsedTimer m_perfWindowTimer;

    // Claude Generated 2026 - Non-covalent interaction overlay state.
    int m_nciSource = 0;               // 0=off, 1=geometry, 2=gfnff, 3=population
    bool m_nciLabelsVisible = true;
    bool m_nciLiveMd = false;          // live GFN-FF contacts during MD (see setNciLiveMd)
    QToolButton* m_nciButton = nullptr;  // bar toggle, mirrors m_nciSource
    QToolButton* m_hbondButton = nullptr;     // Claude Generated 2026 - see setQuickAccess()
    QToolButton* m_hydrogenButton = nullptr;
    QToolButton* m_moleculesButton = nullptr;
    QToolButton* m_styleButton = nullptr;
    QToolButton* m_lookButton = nullptr;
    AtomLabel m_atomLabelMode = AtomLabel::None;
    HydrogenDisplay m_hydrogenDisplay = HydrogenDisplay::All;
    QSet<QString> m_hiddenMoleculeKinds;  // Claude Generated 2026 - see setHiddenMoleculeKinds
    void pushVisibilityToScene();  // H display + hidden kinds, with the Build-mode override
    nci::Options m_nciOptions;
    nci::Result m_nciResult;
    QVector<QVector<int>> m_nciRings;  // ring perception cache (topology, not geometry)
    bool m_nciRingsValid = false;
    bool m_nciLiveContacts = false;    // next refresh got a raw list from the force field
    nci::Palette m_nciPalette;        // user overrides of the interaction colours
    bool m_fragmentTint = false;      // mirrored for view presets
    float m_fragmentTintStrength = 0.6f;
    float m_fragmentScale = 1.0f;     // mirrored for view presets
    /// Recompute (geometry source) or re-fit (calculated sources) the overlay for
    /// the current frame and push it to the scene.
    void refreshNciOverlay();
    /// Translate the current contact list into scene overlay segments.
    void pushNciToScene();
    /// Drop the ring cache after a topology change (bond edit, dynamic bonds).
    void invalidateNciTopology() { m_nciRingsValid = false; }
    /// Above this atom count the per-frame geometric scan is skipped unless the
    /// user explicitly asks for it (the close-contact pass is a full O(N^2)).
    static constexpr int kNciAtomLimit = 5000;

    // Rotation / camera state
    RotationMode m_rotationMode = RotationMode::Model;
    QQuaternion m_modelRotation;

    // Mouse interaction
    bool m_leftMousePressed = false;
    bool m_rightMousePressed = false;
    QPoint m_lastMousePos;
    QPoint m_leftPressPos;       // where the left button went down (click vs drag)
    bool m_leftDragged = false;  // set once the cursor moves past the click threshold
    QPoint m_rightPressPos;      // where the right button went down (click vs pan-drag)
    bool m_rightDragged = false; // right-click (no drag) clears the selection

    // Claude Generated 2026 - Interactive-sim grab state
    bool m_simulationActive = false;
    int m_grabbedAtom = -1;
    double m_grabStrength = 0.1;
    double m_grabAlpha = 0.4;
    int m_grabMaxShells = 3;

    // Force-vector overlay (opt-in)
    bool m_forceVectorsVisible = false;
    QVector<QVector<int>> m_forceAdjacency;

    // Iso-potential shell + vector-field viz state (mirrors SceneController params).
    bool m_potVizEnabled = false;
    bool m_wallHarmonic = true;
    double m_wallTemp = 298.15;
    float m_wallBeta = 6.0f;
    bool m_potArrowsEnabled = false;
    int  m_potArrowResolution = 4;

    // Confinement-wall overlay (driven by Simulation config; hideable via the
    // Display panel). m_wallEnabled reflects the config; m_wallVisibleOverride is
    // the Display-panel checkbox. The wireframe is shown only when both are true.
    bool m_wallEnabled = false;
    int m_wallType = 0;
    QVector3D m_wallMin, m_wallMax;
    float m_wallRadius = 0.0f;
    bool m_wallVisibleOverride = true;
    int m_wallViolationCount = 0;       // atoms currently outside the wall region
    void applyWallVisibility();  // rebuild/hide geometry from current state
    /// Recompute out-of-bounds atom count from the current frame; recolours the
    /// wall wireframe (red on violations) and emits wallViolationChanged.
    void computeWallViolations();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
};

#endif // MOLECULEVIEWER_H
