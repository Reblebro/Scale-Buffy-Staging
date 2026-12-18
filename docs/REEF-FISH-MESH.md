# Reef Fish Render Mesh

The Quest lab's autonomous reef fish used to render as two low-sided ellipsoid
tubes with a flat triangular tail. `src/leviathan-fish-mesh.hpp` now builds a
single procedural render mesh pair for the two `DynamicTail` segments while the
water physics stays unchanged.

## Shape and materials

- Deep, laterally compressed reef-fish body with a tapered snout, arched back,
  pale countershaded belly, lateral electric stripe, dark saddle and gill arc.
- Short peduncle matching the torso's dark rear collar at the dynamic hinge.
- Large forked caudal fin with curved rays, dark root and golden trailing edge.
- Spined dorsal sail, anal fin, paired swept pectoral fins and paired pelvic
  fins; all are part of the two segment meshes.
- Glassy eyes on both flanks with a dark pupil, amber iris and cool rim.
- Smooth per-vertex normals accumulated from the generated faces.

## Quest rendering and 120 Hz budget

`quest2/app/src/main/cpp/quest.cpp` packs the CPU double-precision mesh into
36-byte interleaved float vertices and uploads both shells once during startup
as static indexed buffers. A dedicated GLES 3 fish shader adds directional light,
a cool fill, specular glint, rim light and subtle anti-aliased scale shimmer
from local coordinates. The torso and tail stay on the physics bone transforms,
so only two indexed draws are submitted per eye (four per stereo frame).

- Torso: 606 vertices, 1110 triangles.
- Tail: 172 vertices, 312 triangles.
- Total: 778 vertices, 1422 triangles, 2856 indices.
- Per-frame CPU work: two model matrices and four `glDrawElements` calls.
- No texture fetch, no dynamic buffer upload and no mesh allocation on frames.

The lab requests 120 Hz through `XR_FB_display_refresh_rate` when the runtime
exposes that extension, logs `VR_REFRESH requested=120`, and falls back to the
runtime's normal refresh rate if the request is refused. With a 120 Hz display
period the frame budget is 8.33 ms; the render mesh's own GPU work is a tiny
fraction of that budget, with the rest reserved for water, terrain and head
tracking. This is a design budget and geometry test, not a claim about measured
headset FPS on hardware not attached to CI.

## Verification

`tests/leviathan-fish-mesh-test.cpp` checks finite positions/normals/colors,
unit normals, outward body normals, no degenerate triangles, index bounds,
triangle/vertex caps, bilateral symmetry, DynamicTail length alignment and
repeated build time. The Quest workflow compiles it with strict warnings and
ASan/UBSan and verifies the `VR_FISH` and `VR_REFRESH` diagnostics are packaged
in the APK.
