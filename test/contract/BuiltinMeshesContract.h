#pragma once

#include <gtest/gtest.h>

#include <loom/builtin/Meshes.h>

#include <span>

TEST(BuiltinMeshes, TriangleEquivalentToFromPositions) {
    const glm::vec3 positions[3] = {
        {0.0f, -0.5f, 0.0f},
        {0.5f, 0.5f, 0.0f},
        {-0.5f, 0.5f, 0.0f},
    };

    const loom::MeshData expected =
        loom::mesh_data::fromPositions(std::span<const glm::vec3>(positions, 3));
    const loom::MeshData actual = loom::builtin::meshes::triangle();

    ASSERT_TRUE(actual.layout.stride == expected.layout.stride);
    ASSERT_TRUE(actual.vertex_data == expected.vertex_data);
    ASSERT_TRUE(actual.local_bounds.min == expected.local_bounds.min);
    ASSERT_TRUE(actual.local_bounds.max == expected.local_bounds.max);
}

TEST(BuiltinMeshes, CubeHasPerFaceNormals) {
    const loom::MeshData cube = loom::builtin::meshes::cube();

    ASSERT_TRUE(static_cast<bool>(cube.validate()));
    ASSERT_TRUE(cube.vertex_data.size() == 24 * 24);
    ASSERT_TRUE(cube.indices.size() == 36);
    ASSERT_TRUE(cube.layout.stride == 24);
}


TEST(BuiltinMeshes, PlaneHasGridAndTexcoords) {
    const loom::MeshData plane = loom::builtin::meshes::makePlane(
        loom::builtin::meshes::PlaneOptions{
            .width = 4.0f, .depth = 2.0f, .segments_x = 3,
            .segments_z = 2});
    ASSERT_TRUE(static_cast<bool>(plane.validate()));
    EXPECT_EQ(plane.layout.stride, 32u);
    EXPECT_EQ(plane.layout.attributes.size(), 3u);
    EXPECT_EQ(plane.vertex_data.size(), 12u * 32u);
    EXPECT_EQ(plane.indices.size(), 3u * 2u * 6u);
    EXPECT_NEAR(plane.local_bounds.min.x, -2.0f, 1e-5f);
    EXPECT_NEAR(plane.local_bounds.max.x, 2.0f, 1e-5f);
    EXPECT_NEAR(plane.local_bounds.min.z, -1.0f, 1e-5f);
    EXPECT_NEAR(plane.local_bounds.max.z, 1.0f, 1e-5f);
}

TEST(BuiltinMeshes, CircleHasFanTopology) {
    const loom::MeshData circle = loom::builtin::meshes::makeCircle(
        loom::builtin::meshes::CircleOptions{.radius = 1.0f,
                                             .segments = 12});
    ASSERT_TRUE(static_cast<bool>(circle.validate()));
    EXPECT_EQ(circle.vertex_data.size(), 13u * 32u);
    EXPECT_EQ(circle.indices.size(), 12u * 3u);
    EXPECT_NEAR(circle.local_bounds.max.x, 1.0f, 1e-5f);
    EXPECT_NEAR(circle.local_bounds.max.z, 1.0f, 1e-5f);
}

TEST(BuiltinMeshes, SphereHasExpectedTopology) {
    const loom::MeshData sphere = loom::builtin::meshes::makeSphere(
        loom::builtin::meshes::SphereOptions{
            .radius = 2.0f, .segments = 16, .rings = 8});
    ASSERT_TRUE(static_cast<bool>(sphere.validate()));
    EXPECT_EQ(sphere.layout.stride, 32u);
    EXPECT_EQ(sphere.vertex_data.size(), 17u * 9u * 32u);
    EXPECT_EQ(sphere.indices.size(), 16u * 8u * 6u);
    EXPECT_NEAR(sphere.local_bounds.min.x, -2.0f, 1e-4f);
    EXPECT_NEAR(sphere.local_bounds.max.y, 2.0f, 1e-4f);
    EXPECT_NEAR(sphere.local_bounds.max.z, 2.0f, 1e-4f);
}

TEST(BuiltinMeshes, CylinderAndConeValidate) {
    const loom::MeshData cylinder = loom::builtin::meshes::makeCylinder(
        loom::builtin::meshes::CylinderOptions{
            .radius = 1.0f, .height = 3.0f, .segments = 16});
    ASSERT_TRUE(static_cast<bool>(cylinder.validate()));
    EXPECT_FALSE(cylinder.indices.empty());
    EXPECT_NEAR(cylinder.local_bounds.min.y, -1.5f, 1e-5f);
    EXPECT_NEAR(cylinder.local_bounds.max.y, 1.5f, 1e-5f);

    const loom::MeshData cone = loom::builtin::meshes::makeCone(
        loom::builtin::meshes::ConeOptions{
            .radius = 1.0f, .height = 2.0f, .segments = 16});
    ASSERT_TRUE(static_cast<bool>(cone.validate()));
    EXPECT_FALSE(cone.indices.empty());
    EXPECT_NEAR(cone.local_bounds.min.y, -1.0f, 1e-5f);
    EXPECT_NEAR(cone.local_bounds.max.y, 1.0f, 1e-5f);
}

TEST(BuiltinMeshes, InvalidOptionsReturnEmptyMesh) {
    const loom::MeshData sphere = loom::builtin::meshes::makeSphere(
        loom::builtin::meshes::SphereOptions{.radius = 0.0f});
    EXPECT_TRUE(sphere.layout.attributes.empty());
    EXPECT_TRUE(sphere.indices.empty());
}


TEST(BuiltinMeshes, TryFactoriesReportInvalidOptions) {
    const auto sphere = loom::builtin::meshes::tryMakeSphere(
        loom::builtin::meshes::SphereOptions{.radius = 0.0f});
    ASSERT_FALSE(sphere);
    EXPECT_EQ(sphere.error().code, loom::Error::Code::InvalidMeshLayout);

    const auto cube = loom::builtin::meshes::tryMakeCube({});
    ASSERT_TRUE(cube);
    EXPECT_FALSE(cube->indices.empty());
}

TEST(BuiltinMeshes, TryPrimitiveReportsUnknownType) {
    loom::builtin::meshes::PrimitiveOptions options;
    options.type = static_cast<loom::builtin::meshes::PrimitiveType>(255);
    const auto result = loom::builtin::meshes::tryMakePrimitive(options);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, loom::Error::Code::InvalidMeshLayout);

    const auto sphere = loom::builtin::meshes::tryMakePrimitive(
        loom::builtin::meshes::PrimitiveOptions{
            .type = loom::builtin::meshes::PrimitiveType::Sphere,
            .radius = 0.0f});
    ASSERT_FALSE(sphere);
}

TEST(BuiltinMeshes, UnifiedFactoryCreatesCubeAndCircle) {
    const loom::MeshData cube = loom::builtin::meshes::makePrimitive(
        loom::builtin::meshes::PrimitiveType::Cube);
    EXPECT_EQ(cube.indices.size(), 36u);
    EXPECT_EQ(cube.layout.stride, 32u);
    EXPECT_EQ(cube.layout.attributes.size(), 3u);

    loom::builtin::meshes::PrimitiveOptions circle_options;
    circle_options.type = loom::builtin::meshes::PrimitiveType::Circle;
    circle_options.radius = 2.0f;
    circle_options.segments = 8;
    const loom::MeshData circle =
        loom::builtin::meshes::makePrimitive(circle_options);
    ASSERT_TRUE(static_cast<bool>(circle.validate()));
    EXPECT_EQ(circle.vertex_data.size(), 9u * 32u);
    EXPECT_EQ(circle.indices.size(), 8u * 3u);
    EXPECT_NEAR(circle.local_bounds.max.x, 2.0f, 1e-5f);
    EXPECT_NEAR(circle.local_bounds.max.z, 2.0f, 1e-5f);
}

TEST(BuiltinMeshes, UnifiedFactoryCreatesSphereCylinderAndCone) {
    loom::builtin::meshes::PrimitiveOptions sphere_options;
    sphere_options.type = loom::builtin::meshes::PrimitiveType::Sphere;
    sphere_options.radius = 1.5f;
    sphere_options.segments = 16;
    sphere_options.rings = 8;
    const loom::MeshData sphere =
        loom::builtin::meshes::makePrimitive(sphere_options);
    ASSERT_TRUE(static_cast<bool>(sphere.validate()));
    EXPECT_EQ(sphere.vertex_data.size(), 17u * 9u * 32u);
    EXPECT_NEAR(sphere.local_bounds.max.y, 1.5f, 1e-4f);

    loom::builtin::meshes::PrimitiveOptions cylinder_options;
    cylinder_options.type = loom::builtin::meshes::PrimitiveType::Cylinder;
    cylinder_options.radius = 0.75f;
    cylinder_options.height = 2.0f;
    cylinder_options.segments = 12;
    const loom::MeshData cylinder =
        loom::builtin::meshes::makePrimitive(cylinder_options);
    ASSERT_TRUE(static_cast<bool>(cylinder.validate()));
    EXPECT_NEAR(cylinder.local_bounds.min.y, -1.0f, 1e-5f);
    EXPECT_NEAR(cylinder.local_bounds.max.y, 1.0f, 1e-5f);

    loom::builtin::meshes::PrimitiveOptions cone_options;
    cone_options.type = loom::builtin::meshes::PrimitiveType::Cone;
    cone_options.radius = 0.75f;
    cone_options.height = 2.0f;
    cone_options.segments = 12;
    const loom::MeshData cone =
        loom::builtin::meshes::makePrimitive(cone_options);
    ASSERT_TRUE(static_cast<bool>(cone.validate()));
    EXPECT_NEAR(cone.local_bounds.min.y, -1.0f, 1e-5f);
    EXPECT_NEAR(cone.local_bounds.max.y, 1.0f, 1e-5f);
}

TEST(BuiltinMeshes, UnifiedFactoryRejectsUnknownType) {
    loom::builtin::meshes::PrimitiveOptions options;
    options.type = static_cast<loom::builtin::meshes::PrimitiveType>(255);
    const loom::MeshData mesh =
        loom::builtin::meshes::makePrimitive(options);
    EXPECT_TRUE(mesh.layout.attributes.empty());
    EXPECT_TRUE(mesh.indices.empty());
}
