# 16. Loom Positioning and VSG Comparison

> Scope: explain what Loom is for, what it is not for, how it differs from
> VulkanSceneGraph (VSG), and which design principles drive its API.

## 1. Short positioning

Loom is a **C++20 Vulkan rendering framework** built from a small core renderer
plus independent helper libraries. It is aimed at developers who want explicit
control over render passes, materials, resource ownership, frame submission,
and scene data, while still having reusable building blocks for models, text,
input, animation, and tools.

Loom is not a general-purpose game engine, an editor, or a drop-in replacement
for a mature scene-graph ecosystem.

## 2. Design philosophy

Loom follows these principles:

1. **Explicit over implicit**
   - Render passes, material bindings, resource lifetime, and frame policies are
     visible in code.
   - Avoid hidden global state and “magic” synchronization.

2. **Small core, independent helpers**
   - `loom` owns the Vulkan renderer, render graph, device, swapchain, resources,
     and contracts.
   - Importers, geometry, text, input, animation, scene, effects, and tools are
     separate libraries. The core does not depend on domain libraries.

3. **Contracts and errors are part of the API**
   - Public operations return `Expected` where failure is normal.
   - Ownership, retirement, and frame boundaries are documented contracts rather
     than conventions.

4. **Composition over inheritance**
   - Rendering behavior is assembled from policies, passes, materials, and
     value types.
   - Avoid deep inheritance trees and God objects.

5. **Samples, tests, and documentation are deliverables**
   - A feature is not considered complete without a runnable sample, contract
     coverage, and synchronized documentation.

6. **No application framework baked into the core**
   - Physics, audio, networking, scripting, editors, and business logic belong
     to the application or external libraries.

## 3. What Loom is good for

- Custom Vulkan renderers and render-pipeline experiments.
- Tools and technical applications where explicit pass/resource control matters.
- Small to medium interactive scenes with first-class C++ APIs.
- Teaching and evaluating Vulkan architecture through readable contracts.
- Projects that want reusable importers, text, geometry, input, animation, and
  scene helpers without adopting a full engine.
- Offscreen/headless rendering, golden-image testing, and renderer diagnostics.

## 4. What Loom is not good for (yet)

- Replacing a mature scene-graph ecosystem such as VSG for very large paged
  worlds.
- Shipping production games that require editor, asset pipeline, physics, audio,
  networking, scripting, or console support out of the box.
- Projects requiring long-term API/ABI stability; Loom is still evolving.
- Cross-platform-first production use; Windows is the current primary platform.
- Spectacular “engine demo” content without additional rendering work; the
  current samples are validation-oriented, not a content showcase.
- Advanced world streaming, terrain LOD, collision, and massive scene paging:
  `loom-world` is experimental and not part of the published library surface.
- Rich UI frameworks: `loom-ui` is under active review and is not published as
  a stable library yet.

## 5. Loom vs VulkanSceneGraph (VSG)

| Area | Loom | VSG |
| --- | --- | --- |
| Primary abstraction | Renderer + RenderGraph + ECS scene helper | Scene graph (`vsg::Node`, groups, states, commands) |
| Rendering control | Explicit passes, materials, policies, submit/lifetime contracts | Scene-graph traversal and state/command graph |
| Scene scale / paging | Basic scene hierarchy; LOD/paging not a published core feature | Mature large-scene/paged-LOD ecosystem |
| API style | C++20, `Expected`, value handles, explicit ownership | C++17 scene-graph API with long-established patterns |
| Ecosystem | Small, focused, in-repo samples/tests | Large ecosystem: viewers, vsgXchange, vsgImGui, examples |
| Platform focus | Windows-first | Cross-platform |
| API stability | Experimental / evolving | Mature and widely used |
| Tooling | Contract tests, golden tests, install check | Viewers, import/export utilities, community tooling |
| Best fit | Custom renderers, tools, prototypes, renderer learning | Large scene visualization, viewers, production scene graphs |

VSG is the better choice when the problem is primarily **scene-graph content at
scale**, when ecosystem maturity matters, or when a production viewer is needed
immediately.

Loom is the better choice when the problem is primarily **renderer architecture
and explicit control**, when the scene can be expressed with a lightweight ECS
or custom data model, or when the team wants to study and extend the rendering
contracts directly.

## 6. Relationship to UI and world modules

Current publication status:

- `loom-ui` — experimental, in-tree, not part of the published library surface.
- `loom-world` — experimental first slice, not part of the published library
  surface.
- `loom-field` — design-only, no target or release schedule.

This is intentional: Loom should not claim a mature UI or large-world story
until those modules have stable contracts, texture/theme behavior, and sample
coverage.
