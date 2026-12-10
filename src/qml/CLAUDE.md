# src/qml: Qt Quick 3D scene

- `viewer3d.qml` is the only scene file; bound to `SceneController` (`../scenecontroller.*`) properties.
- Camera is fixed and axis-aligned; the molecule rotates under `moleculeRoot`. C++ replicates the projection for picking and labels (Quick3D `Viewport`/`Camera` are private headers).
- Atoms and bonds are `QQuick3DInstancing` (`../atominstancing.*`, `../bondinstancing.*`); effects via `ExtendedSceneEnvironment`.
- Transparency of instanced overlays needs the alpha in the instance colour plus `alphaMode: Blend`.
- A QML change is not verifiable from the agent's shell; the operator checks it on screen.
- Isosurfaces (`SurfaceModel` in `MoleculeModels.qml`): geometry from `inst` (the headset gets copies through `XrSceneBridge`), lit, both faces drawn; drawn offscreen in `test_instancing_mirror` section 6.
- VR panel text is translated: every visible string is `qsTrId("vr.<panel>.<item>")` with `//% "English text"` directly above (`//:` for a note to the translator). A text naming another label ("View ▸ Speed", "Next") inserts it with `%1`, never repeats it.
- After a VR text change: `cmake --build build --target update_vr_translations` (scans only the VR QML), then translate the new entries in `translations/qurcuma_vr_de.ts`. Details: [vr.md](../../docs/architecture/vr.md)
