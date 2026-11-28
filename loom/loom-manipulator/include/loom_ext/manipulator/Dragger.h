#pragma once

#include <loom_ext/Export.h>
#include <loom_ext/manipulator/Constraint.h>
#include <loom_ext/manipulator/DraggerCallback.h>
#include <loom_ext/manipulator/MotionCommand.h>
#include <loom_ext/manipulator/PointerInfo.h>
#include <loom_ext/scene/Scene.h>

#include <memory>
#include <string_view>
#include <vector>

namespace loom::manipulator {

// OSG-style dragger: hit-tests handles, runs a start/move/finish interaction,
// and dispatches constrained commands to callbacks.
class LOOM_MANIPULATOR_API Dragger {
public:
    Dragger() = default;
    virtual ~Dragger() = default;
    Dragger(const Dragger&) = delete;
    Dragger& operator=(const Dragger&) = delete;

    virtual std::string_view name() const noexcept = 0;

    virtual Hit hitTest(const PointerInfo& pointer,
                        const scene::Transform& transform) const = 0;

    virtual bool begin(const PointerInfo& pointer,
                       const scene::Transform& transform) = 0;
    virtual bool update(const PointerInfo& pointer) = 0;
    virtual void end() noexcept = 0;

    bool handle(const PointerInfo& pointer,
                const scene::Transform& transform);

    virtual void addConstraint(std::shared_ptr<Constraint> constraint);
    virtual void clearConstraints();
    virtual void addCallback(std::shared_ptr<DraggerCallback> callback);
    virtual void clearCallbacks();

protected:
    bool dispatch(MotionCommand& command);

    std::vector<std::shared_ptr<Constraint>>     constraints_;
    std::vector<std::shared_ptr<DraggerCallback>> callbacks_;
};

// Composes several draggers and routes the interaction to the first hit child.
class LOOM_MANIPULATOR_API CompositeDragger final : public Dragger {
public:
    std::string_view name() const noexcept override;

    void addDragger(std::unique_ptr<Dragger> dragger);
    void clearDraggers();
    std::size_t draggerCount() const noexcept;

    void addConstraint(std::shared_ptr<Constraint> constraint) override;
    void clearConstraints() override;
    void addCallback(std::shared_ptr<DraggerCallback> callback) override;
    void clearCallbacks() override;

    Hit hitTest(const PointerInfo& pointer,
                const scene::Transform& transform) const override;
    bool begin(const PointerInfo& pointer,
               const scene::Transform& transform) override;
    bool update(const PointerInfo& pointer) override;
    void end() noexcept override;

private:
    std::vector<std::unique_ptr<Dragger>> draggers_;
    Dragger*                              active_ = nullptr;
};

}  // namespace loom::manipulator
