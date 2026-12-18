# Loveling Fish Render Mesh

The Loveling is a second, friendly reef species built beside the realistic reef
fish. It uses the same `FishVertex`/`FishMesh` format and the same two-segment
`DynamicTail` mount and `ReefFish` dimensions, so it can share the reef school
render path and physics layout while having a completely different silhouette.

`src/leviathan-loveling-fish-mesh.hpp` builds the mesh procedurally. No new
audio, textures or external meshes are used.

## Shape and materials

- Plump, round bean body with a broad blunt forehead. It is much wider in
  proportion to its height than the realistic reef fish, giving it a soft,
  huggable silhouette.
- Big sideways heart caudal fin on a short stubby peduncle. The front point
  grows from the tail hinge, both round lobes reach the rear tip, and a clear
  centre notch makes the heart shape read from either side.
- Two rounded soft ear fins on the upper sides of the head and a small symmetric back crest.
- Two large rounded mitten-like pectoral hug fins on the flanks and two tiny
  rounded belly fins.
- Oversized glossy eyes with dark pupils, warm amber irises, cream rims and
  separate white catch-lights.
- Rosy cheek patches below the eyes.
- Thin dark-rose stitched smile across the blunt front face, curving up at the
  corners. It follows the front ring ellipse and sits just off the surface so
  it stays visible from the front.
- Warm coral, apricot, vanilla and pink palette with pale back freckles.

## Geometry and budget

- Torso: 876 vertices, 1622 triangles.
- Tail: 156 vertices, 280 triangles.
- Total: 1032 vertices, 1902 triangles, 5706 indices.
- Height about 0.513 m and full span about 0.531 m at `ReefFish` length 0.8 m.
- Heart notch depth about 0.045 m.
- Generation time is about 0.062 ms on the test machine. The frame path submits
  the same two indexed draws per eye as the realistic fish.
- CPU mesh generation only. This is not a measured headset FPS claim.

## Verification

`tests/leviathan-loveling-fish-mesh-test.cpp` checks finite positions, normals
and colors, unit normals, outward body normals, no degenerate triangles, index
range, vertex/triangle caps, bilateral symmetry, full `DynamicTail` span, round
body proportions, separate paired ear fins, the heart tail's two mirrored lobes
and rear notch, presence
of dark pupils, white catch-lights, blush patches, smile strip and warm fins,
deterministic repeat generation and generation time under one 120 Hz frame.

The Quest workflow compiles this test with strict warnings (`-Isrc`) and
ASan/UBSan. The offscreen helper used for visual review is not committed.

## Quest integration

`quest2/app/src/main/cpp/quest.cpp` uploads both Loveling parts with the same
packed fish vertex format and draws them through the same fish shader after the
realistic reef fish. A small school of three Lovelings follows slow bobbing
loops near the player, using `OceanClock` ticks for smooth motion independent
of frame rate. Each fish gets a gentle tail wag around the real two-segment
hinge from the shared `lovelingSwimPose` helper. The packed mesh stays static;
the frame path adds six model matrices and six indexed draws for the school.

The APK build check looks for the `VR_FISH mesh=loveling` diagnostic.

## Current status

- Render mesh, geometry test, CI step and Quest render hook are in place on
  staging.
- Visual shape was checked with a local flat-shaded offscreen preview from the
  front, side and three-quarter angles.
- The Quest APK and headset rendering were not built or tested here. Real
  device placement, lighting and motion still need a headset check.
