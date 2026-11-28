#pragma once

#include <loom/Export.h>

// Central forward declarations for Loom types. Headers that only need a
// pointer/reference include this file instead of repeating declarations.

namespace loom {

class AllocatorPolicy;
class BackendPolicy;
class Buffer;
class BufferView;
class Camera;
class CommandBuffer;
class CommandPoolPolicy;
class CullPolicy;
class DeletionQueue;
class ExternalSemaphore;
class FrameContext;
class LifetimePolicy;
class Material;
class Mesh;
class PassBuilder;
class Pipeline;
class PresentPolicy;
class QueryPool;
class RecordedCommands;
class Renderer;
class RenderGraph;
class ResourceManager;
class SubmitPolicy;
class SyncPolicy;
class Texture;
class Window;

struct BoundingBox;
struct BufferDesc;
struct DepthDesc;
struct FrameParams;
struct FrameSignal;
struct FrameSync;
struct MaterialDesc;
struct MeshData;
struct Profile;
struct Rect2D;
struct RenderItem;
struct SubmitContext;
struct TextureDesc;
struct VertexLayout;
struct Viewport;
struct WindowDesc;

enum class DepthFormat : unsigned char;
enum class TextureFormat : unsigned char;

template <typename T>
class BorrowedResource;

template <typename T>
class OwnedResource;

template <typename T>
class ResourceView;

template <typename T>
class SharedResource;

}  // namespace loom
