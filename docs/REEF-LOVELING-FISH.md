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

## Smart school movement

The shared `LovelingSchool` steers three fish at the fixed 120 Hz physics step:

- Each fish seeks a slowly moving friendly orbit slot around the swimmer.
- If the swimmer moves away, the school closes the gap and gathers again.
- Swimmer motion raises a bounded excitement level: excited fish tighten
  their orbit, circle faster, turn faster and wag their tails more. A still
  swimmer lets the school settle down again.
- Fish bank into turns and pitch slightly with vertical motion, using a
  full orientation that matches the Quest quaternion.
- Each fish has its own small personality. When the swimmer stays calm, the
  friendly fish stop orbiting and hover a friendly distance away, turned so
  their glossy eyes and smile face the swimmer, with a small playful head
  tilt. The shy fish keeps circling at first, then warms up after about ten
  quiet seconds to a cautious half-gaze from a respectful distance. Any
  swimmer movement makes it back off again. When the swimmer moves fast, the
  bold fish gets a short playful sprint and swims just ahead of the
  swimmer like a guide before drifting back to its orbit slot.
- A sudden lunge straight at a fish startles it into a short sideways dodge
  with a faster tail flick. The shy fish flinches first, the friendly fish
  next, and the bold fish only dodges a real lunge. Each dodge fades within
  a second or two and has a short cooldown, so the school returns to its
  orbit.
- A happy fish does an occasional happy barrel roll: one full roll on top of
  its small banked lean, with a tiny hop up. Happiness rises during a calm
  face-to-face visit or close play with the swimmer. The bold and friendly
  fish reach it first; the shy fish stays reserved. A scare or lunge aborts
  the roll, and a short cooldown keeps rolls occasional.
- Two Lovelings that pass close greet each other: the nearer fish turns to its
  friend for a moment, nods and wags a little harder before drifting back to
  its orbit. A fish busy looking at the swimmer keeps facing the swimmer.
- All fish keep personal space from the swimmer and from each other.
- Soft pool walls and depth guards keep the school inside the water.
- Heading turns at a bounded rate, and tail wag amplitude and speed follow
  swimming effort, turn rate, excitement and startle around the real
  two-segment hinge.

The steering is deterministic, sanitizes non-finite inputs, and does not touch
the player physics or the shared water field. Tests cover calm visits with
face-to-face heading, shy-fish restraint and warm-up, bounded head tilt,
startle dodges that fade, happy barrel rolls that stay inside the pool and
finish cleanly, friend greetings between passing fish, and the bold fish
leading a fast swimmer inside the pool.

## Quest integration

`quest2/app/src/main/cpp/quest.cpp` uploads both Loveling parts with the same
packed fish vertex format and draws them through the same fish shader after the
realistic reef fish. `TrackedSwimmer` advances the school on each accepted
120 Hz tick using the swimmer's local position. The frame path only renders the
school state and adds six model matrices and six indexed draws. The packed mesh
stays static.

The APK build check looks for the `VR_FISH mesh=loveling` diagnostic.

## Current status

- Render mesh, smart school steering, geometry tests, CI step and Quest render
  hook are in place on staging.
- Visual shape was checked with a local flat-shaded offscreen preview from the
  front, side and three-quarter angles.
- The Quest APK and headset rendering were not built or tested here. Real
  device placement, lighting and motion still need a headset check.
