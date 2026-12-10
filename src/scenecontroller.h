// Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
//
// SceneController — the Qt Quick 3D "view-model" behind MoleculeViewer. Owns the
// atom/bond instancing objects, computes per-instance geometry (bond orientation
// quaternion mirrors the former Qt3D path), and exposes effect + camera/transform
// state as Q_PROPERTYs that viewer3d.qml binds to. C++ (view.cpp) drives mouse,
// picking and grab; QML stays declarative. Claude Generated.
#pragma once

#include "core/moleculedata.h"  // moldata::Ellipsoid

#include <QColor>
#include <QQuick3DGeometry>
#include <QHash>
#include <QObject>
#include <QPair>
#include <QSet>
#include <QQuaternion>
#include <QRectF>
#include <QVariant>
#include <QVector3D>
#include <QVector>

class AtomInstancing;
class BondInstancing;
class QQuick3DInstancing;
class QQuick3DGeometry;
class SurfaceGeometry;

class SceneController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QQuick3DInstancing* atomInstancing READ atomInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing* bondInstancing READ bondInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing* arrowShaftInstancing READ arrowShaftInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing* arrowTipInstancing READ arrowTipInstancing CONSTANT)
    Q_PROPERTY(bool forceVectorsVisible READ forceVectorsVisible NOTIFY forceVectorsChanged)
    // Measurement overlay (distance/angle/dihedral) + RMSD overlay structure (M2)
    Q_PROPERTY(QQuick3DInstancing* measureLineInstancing READ measureLineInstancing CONSTANT)
    Q_PROPERTY(QString measurementText READ measurementText NOTIFY measurementChanged)
    Q_PROPERTY(bool measurementActive READ measurementActive NOTIFY measurementChanged)
    // Claude Generated 2026 - Per-atom overlay labels. Each entry is a map
    // {px,py,pz (local atom position), text}; viewer3d.qml projects them to screen
    // reactively (so rotation/zoom/pan need no C++ recompute).
    Q_PROPERTY(QVariantList atomLabels READ atomLabels NOTIFY labelsChanged)
    Q_PROPERTY(QQuick3DInstancing* overlayAtomInstancing READ overlayAtomInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing* overlayBondInstancing READ overlayBondInstancing CONSTANT)
    Q_PROPERTY(bool overlayVisible READ overlayVisible NOTIFY overlayChanged)
    // Confinement-wall wireframe (harmonic walls from the interactive MD config).
    // Lives under moleculeRoot so it rotates with the structure; the wall bounds
    // are in intrinsic atom coordinates (the molecule's own frame).
    Q_PROPERTY(QQuick3DInstancing* wallInstancing READ wallInstancing CONSTANT)
    Q_PROPERTY(bool wallVisible READ wallVisible NOTIFY wallChanged)
    // Wall wireframe transparency (0=invisible .. 1=opaque). The per-segment
    // colour carries the grey/red RGB; the material baseColor alpha binds to
    // this so opacity is adjustable without rebuilding the geometry.
    Q_PROPERTY(qreal wallOpacity READ wallOpacity WRITE setWallOpacity NOTIFY wallChanged)
    // Iso-potential shell overlay: 3 concentric shells showing the force gradient
    // around the confinement wall. Optional, enabled via Display panel.
    Q_PROPERTY(QQuick3DInstancing* wallPotShellsInstancing READ wallPotShellsInstancing CONSTANT)
    Q_PROPERTY(bool wallPotShellsVisible READ wallPotShellsVisible NOTIFY wallChanged)
    // Wall force vector field: arrows sampled on the boundary and outer shells.
    Q_PROPERTY(QQuick3DInstancing* wallForceShaftsInstancing READ wallForceShaftsInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing* wallForceTipsInstancing READ wallForceTipsInstancing CONSTANT)
    Q_PROPERTY(bool wallForceArrowsVisible READ wallForceArrowsVisible NOTIFY wallChanged)
    // Claude Generated 2026 - Unit cell of a loaded cif: the parallelepiped the
    // lattice vectors span, under moleculeRoot like the wall (intrinsic coords).
    Q_PROPERTY(QQuick3DInstancing* cellInstancing READ cellInstancing CONSTANT)
    Q_PROPERTY(bool cellVisible READ cellVisible NOTIFY cellChanged)
    // Claude Generated 2026 - Isosurfaces of a wavefunction (orbital lobes or electron density),
    // model-local Angstrom like the cell. A = positive lobe or density, B = negative lobe.
    Q_PROPERTY(QQuick3DGeometry* surfaceGeometryA READ surfaceGeometryA CONSTANT)
    Q_PROPERTY(QQuick3DGeometry* surfaceGeometryB READ surfaceGeometryB CONSTANT)
    Q_PROPERTY(bool surfaceAVisible READ surfaceAVisible NOTIFY surfaceChanged)
    Q_PROPERTY(bool surfaceBVisible READ surfaceBVisible NOTIFY surfaceChanged)
    Q_PROPERTY(QColor surfaceColorA READ surfaceColorA NOTIFY surfaceChanged)
    Q_PROPERTY(QColor surfaceColorB READ surfaceColorB NOTIFY surfaceChanged)
    Q_PROPERTY(float surfaceOpacity READ surfaceOpacity NOTIFY surfaceChanged)
    // Claude Generated 2026 - Non-covalent interaction overlay: dashed lines
    // between contact partners. Endpoints are in intrinsic atom coordinates (like
    // the wall), so the Model lives under moleculeRoot and rotates with the
    // structure. nciLabels uses the same {px,py,pz,text} map shape as atomLabels
    // (plus a "color" key) and is drawn by the same reprojecting QML delegate.
    Q_PROPERTY(QQuick3DInstancing* nciInstancing READ nciInstancing CONSTANT)
    /// Claude Generated 2026 - Shells around the selected atoms (drawn by the headset scene only).
    Q_PROPERTY(QQuick3DInstancing* selectionHaloInstancing READ selectionHaloInstancing CONSTANT)
    /// Number of selected atoms; the headset shows the selection shells only while it is > 0.
    Q_PROPERTY(int selectionCount READ selectionCount NOTIFY selectionChanged)
    /// Claude Generated (Dec 2026) - translucent shells around the atoms a simulation holds in place
    /// (desktop and headset); held bond lengths are drawn as thicker gold bonds in the bond table.
    Q_PROPERTY(QQuick3DInstancing* heldHaloInstancing READ heldHaloInstancing CONSTANT)
    Q_PROPERTY(bool heldAtomsVisible READ heldAtomsVisible NOTIFY heldChanged)
    Q_PROPERTY(bool nciVisible READ nciVisible NOTIFY nciChanged)
    Q_PROPERTY(QVariantList nciLabels READ nciLabels NOTIFY nciChanged)
    // Rubber-band (box) selection rectangle in viewport pixels (structure editing).
    Q_PROPERTY(bool rubberBandActive READ rubberBandActive NOTIFY rubberBandChanged)
    Q_PROPERTY(QRectF rubberBandRect READ rubberBandRect NOTIFY rubberBandChanged)
    // Edit-mode key/mouse hint (2D overlay); empty string = hidden.
    Q_PROPERTY(QString editHint READ editHint NOTIFY editHintChanged)

    // Visibility per rendering mode.
    Q_PROPERTY(bool atomsVisible READ atomsVisible NOTIFY appearanceChanged)
    Q_PROPERTY(bool bondsVisible READ bondsVisible NOTIFY appearanceChanged)
    Q_PROPERTY(bool blendEnabled READ blendEnabled NOTIFY appearanceChanged)
    Q_PROPERTY(QColor backgroundColor READ backgroundColor NOTIFY appearanceChanged)
    // Image export: SSAA VeryHigh (vs interactive MSAA) + transparent clear colour.
    Q_PROPERTY(bool highQualityAA READ highQualityAA NOTIFY appearanceChanged)
    Q_PROPERTY(bool transparentBackground READ transparentBackground NOTIFY appearanceChanged)

    // Post-processing (these finally do something, vs the old Qt3D stubs).
    Q_PROPERTY(bool ssaoEnabled READ ssaoEnabled NOTIFY effectsChanged)
    Q_PROPERTY(float ssaoStrength READ ssaoStrength NOTIFY effectsChanged)
    Q_PROPERTY(bool bloomEnabled READ bloomEnabled NOTIFY effectsChanged)
    Q_PROPERTY(bool hdrEnabled READ hdrEnabled NOTIFY effectsChanged)
    Q_PROPERTY(float exposure READ exposure NOTIFY effectsChanged)
    Q_PROPERTY(bool tonemapEnabled READ tonemapEnabled NOTIFY effectsChanged)
    Q_PROPERTY(bool fogEnabled READ fogEnabled NOTIFY effectsChanged)
    Q_PROPERTY(float fogDensity READ fogDensity NOTIFY effectsChanged)
    Q_PROPERTY(float fogDistance READ fogDistance NOTIFY effectsChanged)
    Q_PROPERTY(bool shadowsEnabled READ shadowsEnabled NOTIFY effectsChanged)
    Q_PROPERTY(bool cornerLight0 READ cornerLight0 NOTIFY effectsChanged)
    Q_PROPERTY(bool cornerLight1 READ cornerLight1 NOTIFY effectsChanged)
    Q_PROPERTY(bool cornerLight2 READ cornerLight2 NOTIFY effectsChanged)
    Q_PROPERTY(bool cornerLight3 READ cornerLight3 NOTIFY effectsChanged)

    // Camera / model transform (driven by the widget's mouse handlers).
    Q_PROPERTY(QVector3D pivotPosition READ pivotPosition NOTIFY transformChanged)
    Q_PROPERTY(QQuaternion rootRotation READ rootRotation NOTIFY transformChanged)
    Q_PROPERTY(float cameraDistance READ cameraDistance NOTIFY transformChanged)
    Q_PROPERTY(QVector3D sceneCenter READ sceneCenter NOTIFY structureChanged)
    Q_PROPERTY(float sceneExtent READ sceneExtent NOTIFY structureChanged)
    Q_PROPERTY(float fieldOfView READ fieldOfView CONSTANT)

public:
    explicit SceneController(QObject* parent = nullptr);

    // Renderer-agnostic atom/bond input (viewer translates MoleculeViewer::Atom).
    struct AtomDatum {
        QVector3D position;
        QString element;
        float charge = 0.0f;
        float radius = 0.0f;   // per-atom draw radius; 0 = fall back to element vdW
        QString type;          // bead/residue type label ("By Type" colouring)
    };
    struct BondDatum {
        int a = 0;
        int b = 0;
        int order = 1;
    };

    // One aligned overlay structure (RMSD target). Holds the geometry plus the
    // per-structure modifiers; the global display styles are applied at rebuild time.
    // Claude Generated 2026.
    struct OverlayStructure {
        QVector<AtomDatum> atoms;
        QVector<BondDatum> bonds;
        QColor tint{ Qt::green };   // per-structure colour modifier (hue/sat shift over the base scheme)
        float sizeScale = 0.8f;     // size relative to the reference's effective scale (1.0 = identical)
        bool visible = true;
    };

    enum ColorScheme { CPK = 0, Monochrome = 1, ByCharge = 2, Custom = 3, ByType = 4 };  // mirrors MoleculeViewer::ColorScheme
    enum RenderingMode { BallAndStick = 0, Wireframe = 1, SpaceFilling = 2, SticksOnly = 3 };

    QQuick3DInstancing* atomInstancing() const;
    QQuick3DInstancing* bondInstancing() const;
    QQuick3DInstancing* arrowShaftInstancing() const;
    QQuick3DInstancing* arrowTipInstancing() const;
    bool forceVectorsVisible() const { return m_forceVectorsVisible; }

    // Force arrow in model-local (intrinsic atom) coordinates: origin at the atom, pointing
    // along the force. Drawn under moleculeRoot, so it turns with the molecule.
    struct Arrow {
        QVector3D origin;
        QVector3D dir; // unit
        float length;  // scene units (Angstrom)
        QColor color;
    };
    void setForceArrows(const QVector<Arrow>& arrows);
    void setForceVectorsVisible(bool on);

    // Measurement overlay
    QQuick3DInstancing* measureLineInstancing() const;
    QString measurementText() const { return m_measurementText; }
    bool measurementActive() const { return !m_measurementText.isEmpty(); }
    /// Model-local measurement lines (consecutive selected atoms) + result label.
    void setMeasurement(const QVector<QPair<QVector3D, QVector3D>>& lines, const QString& text);

    // RMSD overlay structures: a list of aligned targets drawn under moleculeRoot. Each
    // inherits the global display styles (rendering mode, atom scale, bond thickness,
    // transparency, base colour scheme) but carries an individual colour tint (hue/sat
    // shift over the base, element identity preserved) and an individual size scale. All
    // visible overlays are packed into the two combined overlay instancing buffers.
    QQuick3DInstancing* overlayAtomInstancing() const;
    QQuick3DInstancing* selectionHaloInstancing() const;
    QQuick3DInstancing* heldHaloInstancing() const;   // Claude Generated (Dec 2026)
    bool heldAtomsVisible() const { return !m_heldAtoms.isEmpty(); }
    /// Claude Generated (Dec 2026) - mark held atoms (zero-based) and held bond lengths (zero-based pairs).
    void setHeld(const QVector<int>& atoms, const QVector<QPair<int, int>>& bonds);
    QQuick3DInstancing* overlayBondInstancing() const;
    bool overlayVisible() const { return m_overlayVisible; }
    int overlayCount() const { return m_overlays.size(); }
    /// Append an aligned overlay structure; returns its index. @p bonds may be empty.
    int addOverlayStructure(const QVector<AtomDatum>& atoms, const QVector<BondDatum>& bonds,
        const QColor& tint, float sizeScale = 0.8f);
    void setOverlayTint(int index, const QColor& tint);
    void setOverlaySize(int index, float sizeScale);
    void setOverlayVisible(int index, bool visible);
    void removeOverlayStructure(int index);
    void clearOverlay();   // clears the whole overlay list

    // Confinement-wall wireframe. Geometry is supplied in intrinsic atom
    // coordinates; the Model lives under moleculeRoot so it rotates with the
    // molecule. setWallVisible(false) clears the geometry.
    QQuick3DInstancing* wallInstancing() const;
    bool wallVisible() const { return m_wallVisible; }
    qreal wallOpacity() const { return m_wallOpacity; }
    void setWallOpacity(qreal opacity);
    /// Rectangular wall: 12 edges of the cuboid [min, max].
    void setWallBox(const QVector3D& min, const QVector3D& max);
    /// Spheric wall (origin-centred): lat/long wireframe of the given radius.
    void setWallSphere(float radius);
    /// Claude Generated 2026 - Unit cell wireframe: the cell spanned by @p a, @p b,
    /// @p c from @p origin (Angstrom, intrinsic coords), its three edges from the
    /// origin in the crystallographic red/green/blue, the rest grey. With repeats
    /// above 1 the outline of the whole na x nb x nc block is drawn as well.
    QQuick3DInstancing* cellInstancing() const;
    bool cellVisible() const { return m_cellPresent && m_cellShown; }
    void setUnitCell(const QVector3D& origin, const QVector3D& a, const QVector3D& b,
        const QVector3D& c, int na, int nb, int nc);
    void clearUnitCell();
    void setUnitCellShown(bool on);
    /// Claude Generated 2026 - Wavefunction isosurfaces. Meshes are interleaved (x y z nx ny nz)
    /// float vertices in model-local Angstrom plus uint32 index triples (wfn::Mesh); an empty
    /// index array hides that surface. Colours and opacity apply to both.
    QQuick3DGeometry* surfaceGeometryA() const;
    QQuick3DGeometry* surfaceGeometryB() const;
    bool surfaceAVisible() const { return m_surfaceShown && m_surfaceAPresent; }
    bool surfaceBVisible() const { return m_surfaceShown && m_surfaceBPresent; }
    QColor surfaceColorA() const { return m_surfaceColorA; }
    QColor surfaceColorB() const { return m_surfaceColorB; }
    float surfaceOpacity() const { return m_surfaceOpacity; }
    void setSurfaces(const QByteArray& verticesA, const QByteArray& indicesA, const QVector3D& minA,
        const QVector3D& maxA, const QByteArray& verticesB, const QByteArray& indicesB,
        const QVector3D& minB, const QVector3D& maxB);
    void clearSurfaces();
    void setSurfaceShown(bool on);
    void setSurfaceStyle(const QColor& a, const QColor& b, float opacity);
    /// Claude Generated 2026 - Thermal ellipsoids, one per atom in atom order
    /// (empty = none). Used only while their count matches the structure's.
    void setAtomEllipsoids(const QVector<moldata::Ellipsoid>& ellipsoids);
    /// Draw atoms that have an ellipsoid as that ellipsoid, its RMS axes times
    /// @p scale (the probability factor, 1.538 for 50 %).
    void setEllipsoidDisplay(bool on, float scale);
    /// Recolour the current wall wireframe (e.g. red on boundary violations).
    void setWallColor(const QColor& color);
    void setWallVisible(bool on);
    // Iso-potential shell overlay (optional visual gradient around the wall).
    // 3 inside shells (blue→teal) + 3 outside shells (yellow→red).
    QQuick3DInstancing* wallPotShellsInstancing() const;
    bool wallPotShellsVisible() const { return m_wallVisible && m_potVizEnabled && m_wallGeom != 0; }
    /// Enable/disable the shells and update the potential parameters.
    void setWallPotentialViz(bool enabled, bool harmonic, double wallTemp, float wallBeta);
    // Wall force vector field: arrows at grid-sampled points showing force direction
    // and magnitude. Resolution = number of points per axis per face (box) or per ring (sphere).
    QQuick3DInstancing* wallForceShaftsInstancing() const;
    QQuick3DInstancing* wallForceTipsInstancing() const;
    bool wallForceArrowsVisible() const { return m_wallVisible && m_potArrowsEnabled && m_wallGeom != 0; }
    void setWallVectorField(bool enabled, int resolution);

    // Claude Generated 2026 - Non-covalent interaction overlay.
    /// One contact line. @c atomA / @c atomB are optional: when set, the dashes are
    /// pulled back to that atom's drawn sphere surface so the overlay still reads in
    /// Space Filling. Pi-stacking passes ring centroids and leaves both at -1.
    struct NciSegment {
        QVector3D a;
        QVector3D b;
        int atomA = -1;
        int atomB = -1;
        QColor color{ 200, 200, 205 };
        float radius = 0.05f;
        QString label;   // empty = no label
        // Claude Generated 2026 - One atom of each end's molecule, for hiding the line
        // with a hidden molecule kind. atomA/atomB for atom-to-atom contacts, a ring
        // atom for pi-stacking (whose ends are centroids, atomA/atomB = -1).
        int ownerA = -1;
        int ownerB = -1;
    };
    QQuick3DInstancing* nciInstancing() const;
    bool nciVisible() const { return m_nciVisible && !m_nciSegments.isEmpty(); }
    QVariantList nciLabels() const { return m_nciLabels; }
    void setNciContacts(const QVector<NciSegment>& contacts);
    void setNciVisible(bool on);
    void setNciLabelsVisible(bool on);

    /// The atom model is shown: in a mode with atom spheres, or while thermal
    /// ellipsoids are drawn (they appear in every mode). Claude Generated 2026.
    bool atomsVisible() const { return m_atomsVisible || ellipsoidsActive(); }
    bool bondsVisible() const { return m_bondsVisible; }
    bool blendEnabled() const { return m_transparency < 0.999f; }
    QColor backgroundColor() const { return m_background; }
    bool highQualityAA() const { return m_highQualityAA; }
    bool transparentBackground() const { return m_transparentBackground; }
    bool ssaoEnabled() const { return m_ssao; }
    float ssaoStrength() const { return m_ssaoStrength; }
    bool bloomEnabled() const { return m_bloom; }
    bool hdrEnabled() const { return m_hdr; }
    float exposure() const { return m_exposure; }
    bool tonemapEnabled() const { return m_tonemap; }
    bool fogEnabled() const { return m_fog; }
    float fogDensity() const { return m_fogDensity; }
    float fogDistance() const { return m_fogDistance; }
    bool shadowsEnabled() const { return m_shadows; }
    bool cornerLight0() const { return m_corner[0]; }
    bool cornerLight1() const { return m_corner[1]; }
    bool cornerLight2() const { return m_corner[2]; }
    bool cornerLight3() const { return m_corner[3]; }

    QVector3D pivotPosition() const { return m_sceneCenter + m_pan; }
    QQuaternion rootRotation() const { return m_rootRotation; }
    float cameraDistance() const { return m_cameraDistance; }
    QVector3D sceneCenter() const { return m_sceneCenter; }
    float sceneExtent() const { return m_sceneExtent; }
    float fieldOfView() const { return m_fov; }

    // --- structure / animation (called by the viewer) ---
    // keepView=true (structure editing: append/delete atoms) skips bounds recompute +
    // camera reset + selection clear, so the molecule stays put under the current view.
    void setStructure(const QVector<AtomDatum>& atoms, const QVector<BondDatum>& bonds,
        bool keepView = false);
    void updatePositions(const QVector<QVector3D>& positions); // sim fast path (same count)
    void updateBonds(const QVector<BondDatum>& bonds);         // Claude Generated 2026 - swap bonds only (no bounds/camera change)
    void clear();
    /// Model-local position (Angstrom) of an atom; zero if out of range. For the XR grab (Claude Generated 2026).
    Q_INVOKABLE QVector3D atomPosition(int index) const;
    /// Claude Generated 2026 - Atom drawn by row @p instance of the atom instance table (-1 = none).
    /// Hidden atoms have no row, so a ray pick's instanceIndex must be mapped through this.
    Q_INVOKABLE int atomIndexForInstance(int instance) const;
    /// Claude Generated 2026 - Direct touch (VR hand input): the drawn atom whose sphere surface is
    /// nearest to the model-local point @p point (Angstrom), if within @p margin (Angstrom) of it, or
    /// inside it; -1 if none. Only atoms as drawn count: hidden ones and hidden spheres do not.
    Q_INVOKABLE int atomAtPoint(const QVector3D& point, float margin) const;
    /// Claude Generated 2026 - Radius (Angstrom) atom @p index is drawn with; 0 if it is not drawn.
    Q_INVOKABLE float atomDrawnRadius(int index) const;
    int atomCount() const { return m_atoms.size(); }
    const QVector<AtomDatum>& atoms() const { return m_atoms; }

    // --- appearance ---
    void setColorScheme(int scheme);
    void setMonochromeColor(const QColor& c);
    void setPrimaryVisible(bool on);   // hide/show the primary (reference) structure
    /** @brief Claude Generated 2026 - Tint the primary (reference) structure the same
     *  way an RMSD overlay is tinted (same colour family, element identity kept). An
     *  invalid QColor() (the default) means "no tint": the primary renders via the
     *  plain colour scheme, as before this existed. Used by the RMSD workspace so a
     *  structure keeps the colour it had as an overlay once it becomes the reference. */
    void setPrimaryTint(const QColor& tint);
    void setHighQualityAA(bool on);          // SSAA VeryHigh (image export)
    void setTransparentBackground(bool on);  // transparent clear (image export)
    /// Deep-copy the render state from @p src (geometry, overlays, appearance, effects,
    /// camera, walls) into a fresh controller — used to render an offscreen export view
    /// without sharing scene-graph nodes with the live viewer. Claude Generated 2026.
    void cloneStateFrom(const SceneController* src);
    void setRenderingMode(int mode);
    void setAtomScaleFactor(float s);
    void setBondThickness(float r);
    void setAtomTransparency(float a);
    void setBackgroundColor(const QColor& c);
    void setSelection(const QVector<int>& indices);
    int selectionCount() const { return m_selection.size(); }
    void setHoverAtom(int index);  // mouse-over highlight (-1 = none)
    // Claude Generated 2026 - Coarse-grained bead types. VTF beads carry a type
    // label instead of an element; the "By Type" scheme derives a stable colour
    // from it, and these let the user override that colour per type.
    /// Colour the "By Type" scheme draws a bead type with (override or derived).
    QColor typeColor(const QString& type) const;

    // Claude Generated 2026 - Fragment tinting for host-guest systems. Each
    // connected component of the bond graph is a fragment; the largest one keeps
    // its plain scheme colour and the others are shifted toward a distinct hue, so
    // guest molecules stand out without losing element identity.
    struct FragmentInfo {
        QString formula;   ///< Hill notation, or bead-type composition for CG beads
        int atomCount = 0;
    };
    /// Claude Generated 2026 - Connected components of the bond graph, largest first
    /// (ties in file order), each with its formula. A pure function of atoms and bonds:
    /// ensureFragments() caches it for the primary structure, RMSD overlays compute
    /// their own (tested in test_fragments).
    struct FragmentSplit {
        QVector<int> fragmentOf;        ///< atom index -> fragment index
        QVector<FragmentInfo> info;     ///< per fragment
    };
    static FragmentSplit computeFragments(const QVector<AtomDatum>& atoms,
        const QVector<BondDatum>& bonds);
    /// Per atom: does it belong to a molecule whose formula is in @p kinds?
    static QVector<bool> computeMoleculeKindMask(const QVector<AtomDatum>& atoms,
        const QVector<BondDatum>& bonds, const QSet<QString>& kinds);
    /// Fragments of the current structure, largest first. Fewer than two means
    /// there is nothing to distinguish.
    QVector<FragmentInfo> fragments() const;
    /// Master switch plus the strength a fragment uses until it gets its own.
    void setFragmentTint(bool on, float defaultStrength);
    bool fragmentTint() const { return m_fragmentTint; }
    float fragmentTintStrength() const { return m_fragmentTintStrength; }
    /// Tint strength of one fragment (override, else the default; 0 for the reference).
    float fragmentTintStrengthFor(int fragment) const;
    /// A negative strength clears the override for that fragment.
    void setFragmentTintStrengthOverride(int fragment, float strength);
    /// Clear every per-fragment override at once (colour, strength, size).
    void clearFragmentOverrides();
    /// Tint colour of a fragment (override or the automatic hue). Fragment 0 is the
    /// reference and is never tinted, so this returns an invalid colour for it.
    QColor fragmentColor(int fragment) const;
    /// An invalid colour clears the override, restoring the automatic hue.
    void setFragmentColorOverride(int fragment, const QColor& color);
    /// Whether this fragment carries a picked colour rather than the automatic one.
    bool hasFragmentColorOverride(int fragment) const;
    void clearFragmentColorOverrides();
    /// Draw scale applied to every fragment except the reference (1.0 = unchanged).
    /// Shrinking the guests, or the host via an override, is often what actually
    /// makes a complex readable.
    void setFragmentScale(float nonReferenceScale);
    float fragmentScale() const { return m_fragmentScale; }
    /// Effective draw scale of a fragment (override, else the global value above).
    float fragmentScaleFor(int fragment) const;
    /// A scale <= 0 clears the override for that fragment.
    void setFragmentScaleOverride(int fragment, float scale);
    void clearFragmentScaleOverrides();
    /// Distinct bead type labels in the current structure with their atom counts,
    /// alphabetically ordered. Empty for all-atom structures.
    QVector<QPair<QString, int>> beadTypes() const;
    void setTypeColorOverride(const QString& type, const QColor& color);
    void clearTypeColorOverrides();
    QHash<QString, QColor> typeColorOverrides() const { return m_typeColors; }
    void setTypeColorOverrides(const QHash<QString, QColor>& overrides);
    // Claude Generated 2026 - Per-atom overlay labels.
    QVariantList atomLabels() const { return m_atomLabels; }
    void setLabelMode(int mode);          // MoleculeViewer::AtomLabel as int
    void setLabelSelectionOnly(bool on);

    // Claude Generated 2026 - Hydrogen display, visual only (the structure keeps its H).
    // Modes: 0 = All, 1 = Polar, 2 = None. Polar follows the skeletal-formula convention
    // of organic chemistry: an H bonded only to carbon is hidden, an H on N, O, S or any
    // other non-carbon atom stays. Hidden atoms are not drawn, labelled or pickable,
    // their bonds are skipped, and an NCI line ending on a hidden H starts at the atom
    // that H is bonded to.
    enum HydrogenDisplay { AllHydrogens = 0, PolarHydrogens = 1, NoHydrogens = 2 };
    struct HydrogenMask {
        QVector<bool> hidden;   // per atom
        QVector<int> parent;    // per hidden H: first bonded atom, -1 if it has none
        int hiddenCount = 0;
    };
    /// The rule itself, a pure function of elements and bonds (tested in test_fragments).
    static HydrogenMask computeHydrogenMask(const QVector<AtomDatum>& atoms,
        const QVector<BondDatum>& bonds, int mode);
    void setHydrogenDisplay(int mode);
    int hydrogenDisplay() const { return m_hydrogenDisplay; }
    bool isAtomHidden(int index) const;   // hidden H or atom of a hidden molecule kind
    int hiddenAtomCount() const;

    // Claude Generated 2026 - Hide molecules by kind (solvent etc.). A kind is a fragment
    // formula (fragments(), Hill notation); every fragment with a hidden formula is hidden
    // like a hidden H, except that NCI contacts to it are dropped instead of rerouted
    // (pi-stacking lines included, via NciSegment::ownerA/ownerB). RMSD overlays hide
    // their own molecules of the same kinds.
    /// Distinct fragment formulas with their molecule count, most numerous first.
    QVector<QPair<QString, int>> moleculeKinds() const;
    void setHiddenMoleculeKinds(const QSet<QString>& formulas);
    QSet<QString> hiddenMoleculeKinds() const { return m_hiddenMoleculeKinds; }
    // Claude Generated 2026 - Structure editing: atoms that currently clash with a
    // moved/placed selection. Drawn RED (priority above the magenta selection) so the
    // user sees what to push apart. Empty = no clashes.
    void setCollisionAtoms(const QVector<int>& indices);
    const QVector<int>& collisionAtoms() const { return m_collisionAtoms; }
    /// Claude Generated 2026 - Transient amber highlight for atoms of a reaction
    /// event (bond formed/broken). Independent of the collision and selection
    /// colouring; the viewer clears it on a timer.
    void setFlashAtoms(const QVector<int>& indices);
    // Claude Generated 2026 - Rubber-band (box) selection. The rect is in viewport
    // pixels; QML draws it as a 2D overlay. atomsInScreenRect() returns the atoms whose
    // projected centres fall inside a pixel rectangle (for selection on release).
    bool rubberBandActive() const { return m_rubberBandActive; }
    QRectF rubberBandRect() const { return m_rubberBandRect; }
    void setRubberBand(const QRectF& rectPx, bool active);
    QVector<int> atomsInScreenRect(const QRectF& rectPx, float viewW, float viewH) const;
    // Edit-mode hint overlay (empty = hidden).
    QString editHint() const { return m_editHint; }
    void setEditHint(const QString& text);

    // --- effects ---
    void setSsao(bool on, float strength);
    void setBloom(bool on);
    void setHdr(bool on);
    void setExposure(float e);
    void setTonemap(bool on);
    void setFog(bool on, float density);
    void setFogDistance(float d); // 0 = fog starts close, 1 = fog starts far
    void setShadows(bool on);
    void setCornerLight(int index, bool on);

    // --- camera transform (from mouse handlers) ---
    void setRootRotation(const QQuaternion& q);
    void setCameraDistance(float d);
    void setPan(const QVector3D& pan);
    QVector3D pan() const { return m_pan; }
    /// Set all camera transform parameters atomically (single transformChanged).
    void setCameraTransform(const QQuaternion& rotation, const QVector3D& pan, float distance);
    /// Set only the rotation (Quick orientation buttons); pan and distance stay.
    void setRootRotationOnly(const QQuaternion& rotation);
    void resetView();              // frame the whole molecule
    void centerAtOrigin();         // shift atoms to COM=origin, reset view
    void fitToBounds(const QVector3D& center, float radius);

    // --- picking / grab math (C++ replicates the axis-aligned camera projection,
    //     so no private QQuick3DViewport/QQuick3DCamera headers are needed) ---
    /// Atom local (intrinsic) position -> world (applies the molecule-root rotation).
    QVector3D modelToWorld(const QVector3D& local) const;
    QVector3D cameraWorldPos() const { return m_sceneCenter + m_pan + QVector3D(0, 0, m_cameraDistance); }
    /// Pick nearest atom under viewport pixel (sx,sy); returns index or -1.
    int pickAtom(float sx, float sy, float viewW, float viewH, int excludeIndex = -1) const;
    /** Claude Generated (Dec 2026) - atom under (sx,sy) within its DRAWN sphere (at least the bond radius), not the
     *  generous pick radius of pickAtom(), so a click on a bond between two atoms is not taken by an atom. */
    int pickAtomDrawn(float sx, float sy, float viewW, float viewH) const;
    /** Claude Generated (Dec 2026) - drawn bond whose projected segment passes within @p maxPx pixels of (sx,sy)
     *  (holdpick::pickBond on the replicated projection); {-1,-1} when none. */
    QPair<int, int> pickBond(float sx, float sy, float viewW, float viewH, float maxPx = 6.0f) const;
    /** Inverse of the pick ray at a reference depth: the model-local point under
     *  the screen position (sx,sy), taken on the camera-facing plane through
     *  @p depthRefLocal. Used by the molecule builder to place atoms where the
     *  user clicks. Claude Generated 2026. */
    QVector3D screenToModelPoint(float sx, float sy, const QVector3D& depthRefLocal,
        float viewW, float viewH) const;
    /// Grab force in Eh/Bohr (model-local) from mouse vs atom's projected position.
    QVector3D computeGrabForce(float mx, float my, int atomIndex,
        float viewW, float viewH, double grabStrength) const;
    /// Claude Generated 2026 - Structure editing: convert a screen-pixel drag into a
    /// model-local translation (in Angstrom). @p dxPx/@p dyPx move in the view plane,
    /// @p dDepthPx moves along the camera axis (depth). @p refLocal is the selection
    /// centroid (intrinsic coords) used to set the pixel->world scale at its depth.
    QVector3D screenDragToModelDelta(float dxPx, float dyPx, float dDepthPx,
        const QVector3D& refLocal, float viewW, float viewH) const;

signals:
    void appearanceChanged();
    void effectsChanged();
    void transformChanged();
    void structureChanged();
    void labelsChanged();
    void forceVectorsChanged();
    void measurementChanged();
    void overlayChanged();
    void wallChanged();
    void cellChanged();
    void surfaceChanged();   // Claude Generated 2026
    void nciChanged();
    void rubberBandChanged();
    void editHintChanged();
    void selectionChanged();   // Claude Generated 2026
    void heldChanged();        // Claude Generated (Dec 2026)

private:
    void rebuildGeometry();        // recompute atom items + bond segments
    void rebuildAtoms();           // recompute only atom items (selection/hover)
    void rebuildOverlays();        // repack the overlay list into the overlay buffers
    void recomputeBounds();
    QColor atomColor(int index) const;
    // Base scheme colour for an element/charge (CPK/Monochrome/ByCharge), ignoring the
    // transient selection/hover/collision state — used as the tint base for overlays.
    QColor schemeColor(const AtomDatum& a) const;
    float atomDrawRadius(const AtomDatum& a) const;  // per-atom radius (bead override or vdW)

    AtomInstancing* m_atomInstancing = nullptr;
    AtomInstancing* m_selectionHaloInstancing = nullptr;   // shells around selected atoms (VR)
    AtomInstancing* m_heldHaloInstancing = nullptr;        // Claude Generated (Dec 2026) - shells around held atoms
    QSet<int> m_heldAtoms;
    QSet<QPair<int, int>> m_heldBonds;                     // (min, max)
    BondInstancing* m_bondInstancing = nullptr;
    BondInstancing* m_arrowShaft = nullptr; // force-vector shafts (#Cylinder)
    BondInstancing* m_arrowTip = nullptr;   // force-vector tips (#Cone)
    bool m_forceVectorsVisible = false;
    BondInstancing* m_measureLines = nullptr; // measurement lines (#Cylinder)
    QString m_measurementText;
    BondInstancing* m_wallLines = nullptr; // confinement-wall wireframe (#Cylinder)
    BondInstancing* m_potShells = nullptr; // iso-potential shell overlay (#Cylinder)
    bool m_wallVisible = false;
    qreal m_wallOpacity = 0.6;     // wireframe alpha (0=invisible .. 1=opaque)
    int m_wallGeom = 0;            // 0=none, 1=sphere, 2=rect (rebuild source)
    QVector3D m_wallMin, m_wallMax;
    float m_wallRadius = 0.0f;
    QColor m_wallColor{ 200, 200, 205 };  // grey; recoloured red on violations
    bool m_potVizEnabled = false;   // show iso-potential shells
    bool m_wallHarmonic = true;     // harmonic (true) or LogFermi (false)
    double m_wallTemp = 298.15;     // energy/force scale (wall_temp, K)
    float m_wallBeta = 6.0f;        // LogFermi steepness β (Å⁻¹)
    BondInstancing* m_wallForceShafts = nullptr; // wall force vector field shafts
    BondInstancing* m_wallForceTips   = nullptr; // wall force vector field tips (cone)
    bool m_potArrowsEnabled = false;
    int  m_potArrowResolution = 4;
    void rebuildWall();            // regenerate segments from m_wallGeom + m_wallColor
    void rebuildWallVectorField(); // regenerate force arrows
    // Claude Generated 2026 - Unit cell of a loaded cif.
    BondInstancing* m_cellLines = nullptr;
    bool m_cellPresent = false;
    bool m_cellShown = true;
    QVector3D m_cellOrigin, m_cellA, m_cellB, m_cellC;
    int m_cellRepeats[3] = { 1, 1, 1 };
    // Claude Generated 2026 - Wavefunction isosurfaces.
    SurfaceGeometry* m_surfaceA = nullptr;
    SurfaceGeometry* m_surfaceB = nullptr;
    bool m_surfaceAPresent = false;
    bool m_surfaceBPresent = false;
    bool m_surfaceShown = true;
    QColor m_surfaceColorA{ 40, 110, 230 };
    QColor m_surfaceColorB{ 230, 80, 40 };
    float m_surfaceOpacity = 0.75f;
    void rebuildCell();
    // Claude Generated 2026 - Thermal ellipsoids of a loaded cif.
    QVector<moldata::Ellipsoid> m_ellipsoids;
    bool m_ellipsoidsShown = false;
    float m_ellipsoidScale = 1.5382f;
    /// Ellipsoids are drawn: switched on and still belonging to this structure
    /// (a count mismatch means the atoms changed since they were read).
    bool ellipsoidsActive() const
    {
        return m_ellipsoidsShown && !m_ellipsoids.isEmpty() && m_ellipsoids.size() == m_atoms.size();
    }
    /// Bond cylinder radius for the current mode: thin in wireframe, and thin
    /// while ellipsoids are drawn so the bonds do not swallow them (ORTEP style).
    float effectiveBondRadius() const;
    // Claude Generated 2026 - Non-covalent interaction overlay (dashed lines).
    BondInstancing* m_nciLines = nullptr;
    QVector<NciSegment> m_nciSegments;
    bool m_nciVisible = false;
    bool m_nciLabelsVisible = true;
    QVariantList m_nciLabels;
    void rebuildNci();             // trim endpoints, expand dashes, build labels
    AtomInstancing* m_overlayAtoms = nullptr; // combined overlay spheres (all structures)
    BondInstancing* m_overlayBonds = nullptr; // combined overlay cylinders (all structures)
    bool m_overlayVisible = false;            // true if any overlay structure is visible
    QVector<OverlayStructure> m_overlays;     // aligned RMSD targets (per-structure tint/size)

    QVector<AtomDatum> m_atoms;
    QVector<BondDatum> m_bonds;
    QVector<int> m_selection;
    // Claude Generated 2026 - Per-atom overlay labels (see rebuildLabels()).
    int m_labelMode = 0;              // 0=None, 1=Element, 2=Type, 3=Index
    bool m_labelSelectionOnly = false;
    QVariantList m_atomLabels;
    void rebuildLabels();
    // Claude Generated 2026 - Visibility state (hydrogen display + hidden molecule kinds);
    // the mask is rebuilt lazily after every structure or bond change (same invalidation
    // points as the fragments).
    int m_hydrogenDisplay = AllHydrogens;
    mutable HydrogenMask m_hydrogenMask;
    mutable bool m_visibilityMaskDirty = true;
    void ensureVisibilityMask() const;
    QSet<QString> m_hiddenMoleculeKinds;
    mutable QVector<bool> m_moleculeHidden;   // per atom, from m_hiddenMoleculeKinds
    mutable int m_hiddenTotal = 0;            // union of hidden H and hidden molecules
    bool isInHiddenMolecule(int index) const;
    // Claude Generated 2026 - Fragment (connected component) state. Recomputed
    // lazily because every structure and bond change invalidates it.
    mutable QVector<int> m_fragmentOf;          // atom index -> fragment index
    mutable QVector<FragmentInfo> m_fragmentInfo;
    mutable bool m_fragmentsDirty = true;
    bool m_fragmentTint = false;
    float m_fragmentTintStrength = 0.6f;
    QHash<int, QColor> m_fragmentColors;        // per-fragment colour overrides
    float m_fragmentScale = 1.0f;               // draw scale of the non-reference fragments
    QHash<int, float> m_fragmentScales;         // per-fragment scale overrides
    QHash<int, float> m_fragmentStrengths;      // per-fragment tint-strength overrides
    /// Per-atom draw radius including its fragment's scale.
    float atomDrawRadiusFor(int atomIndex) const;
    void ensureFragments() const;
    QColor applyFragmentTint(const QColor& base, int atomIndex) const;
    /// Scheme colour of one atom including its fragment tint.
    QColor schemeColorFor(int atomIndex) const;

    // Claude Generated 2026 - User-chosen colours per bead type; empty = the
    // deterministic hue from typeColor() is used.
    QHash<QString, QColor> m_typeColors;
    QVector<int> m_collisionAtoms;  // Claude Generated 2026 - clashing atoms (drawn red)
    QVector<int> m_flashAtoms;      // Claude Generated 2026 - reaction-event atoms (drawn amber)
    int m_hoverAtom = -1;
    bool m_rubberBandActive = false;        // Claude Generated 2026 - box-select overlay
    QRectF m_rubberBandRect;                // viewport pixels
    QString m_editHint;                     // Claude Generated 2026 - edit-mode hint HUD

    // appearance state
    int m_colorScheme = CPK;
    int m_renderingMode = BallAndStick;
    QColor m_monochrome{ 200, 200, 200 };
    QColor m_background{ 28, 34, 48 };
    float m_atomScaleFactor = 1.0f;
    float m_bondRadius = 0.15f;
    float m_transparency = 1.0f;
    bool m_atomsVisible = true;
    bool m_bondsVisible = true;
    bool m_primaryVisible = true;   // primary (reference) structure shown? (RMSD workspace)
    QColor m_primaryTint;           // invalid = no tint (RMSD workspace, see setPrimaryTint)
    bool m_highQualityAA = false;        // SSAA VeryHigh (export) vs MSAA High (interactive)
    bool m_transparentBackground = false; // transparent clear colour (export/compositing)

    // effects state
    bool m_ssao = true;
    float m_ssaoStrength = 1.0f;
    bool m_bloom = true;
    bool m_hdr = true;
    float m_exposure = 1.0f;
    bool m_tonemap = true;
    bool m_fog = false;
    float m_fogDensity = 0.7f;
    float m_fogDistance = 0.2f; // 0..1: where the depth fog starts across the molecule
    bool m_shadows = false;
    bool m_corner[4] = { true, true, false, false };

    // transform state
    QVector3D m_sceneCenter;
    float m_sceneExtent = 10.0f;
    QQuaternion m_rootRotation;
    float m_cameraDistance = 30.0f;
    QVector3D m_pan;
    float m_fov = 45.0f; // vertical FoV (degrees); matches the former Qt3D camera + viewer3d.qml
};
