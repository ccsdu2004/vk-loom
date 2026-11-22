#pragma once

#include <gtest/gtest.h>

#include <loom_ext/geometry/Primitives.h>

#include <span>

TEST(BuiltinMeshes, TriangleEquivalentToFromPositions) {
    const glm::vec3 positions[3] = {
        {0.0f, -0.5f, 0.0f},
        {0.5f, 0.5f, 0.0f},
        {-0.5f, 0.5f, 0.0f},
    };

    const loom::MeshData expected =
        loom::mesh_data::fromPositions(std::span<const glm::vec3>(positions, 3));
    const loom::MeshData actual = loom::geometry::triangle();

    ASSERT_TRUE(actual.layout.stride == expected.layout.stride);
    ASSERT_TRUE(actual.vertex_data == expected.vertex_data);
    ASSERT_TRUE(actual.local_bounds.min == expected.local_bounds.min);
    ASSERT_TRUE(actual.local_bounds.max == expected.local_bounds.max);
}

TEST(BuiltinMeshes, CubeHasPerFaceNormals) {
    const loom::MeshData cube = loom::geometry::cube();

    ASSERT_TRUE(static_cast<bool>(cube.validate()));
    ASSERT_TRUE(cube.vertex_data.size() == 24 * 24);
    ASSERT_TRUE(cube.indices.size() == 36);
    ASSERT_TRUE(cube.layout.stride == 24);
}


TEST(BuiltinMeshes, PlaneHasGridAndTexcoords) {
    const loom::MeshData plane = loom::geometry::makePlane(
        loom::geometry::PlaneOptions{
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
    const loom::MeshData circle = loom::geometry::makeCircle(
        loom::geometry::CircleOptions{.radius = 1.0f,
                                             .segments = 12});
    ASSERT_TRUE(static_cast<bool>(circle.validate()));
    EXPECT_EQ(circle.vertex_data.size(), 13u * 32u);
    EXPECT_EQ(circle.indices.size(), 12u * 3u);
    EXPECT_NEAR(circle.local_bounds.max.x, 1.0f, 1e-5f);
    EXPECT_NEAR(circle.local_bounds.max.z, 1.0f, 1e-5f);
}

TEST(BuiltinMeshes, SphereHasExpectedTopology) {
    const loom::MeshData sphere = loom::geometry::makeSphere(
        loom::geometry::SphereOptions{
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
    const loom::MeshData cylinder = loom::geometry::makeCylinder(
        loom::geometry::CylinderOptions{
            .radius = 1.0f, .height = 3.0f, .segments = 16});
    ASSERT_TRUE(static_cast<bool>(cylinder.validate()));
    EXPECT_FALSE(cylinder.indices.empty());
    EXPECT_NEAR(cylinder.local_bounds.min.y, -1.5f, 1e-5f);
    EXPECT_NEAR(cylinder.local_bounds.max.y, 1.5f, 1e-5f);

    const loom::MeshData cone = loom::geometry::makeCone(
        loom::geometry::ConeOptions{
            .radius = 1.0f, .height = 2.0f, .segments = 16});
    ASSERT_TRUE(static_cast<bool>(cone.validate()));
    EXPECT_FALSE(cone.indices.empty());
    EXPECT_NEAR(cone.local_bounds.min.y, -1.0f, 1e-5f);
    EXPECT_NEAR(cone.local_bounds.max.y, 1.0f, 1e-5f);
}

TEST(BuiltinMeshes, InvalidOptionsReturnEmptyMesh) {
    const loom::MeshData sphere = loom::geometry::makeSphere(
        loom::geometry::SphereOptions{.radius = 0.0f});
    EXPECT_TRUE(sphere.layout.attributes.empty());
    EXPECT_TRUE(sphere.indices.empty());
}


TEST(BuiltinMeshes, TryFactoriesReportInvalidOptions) {
    const auto sphere = loom::geometry::tryMakeSphere(
        loom::geometry::SphereOptions{.radius = 0.0f});
    ASSERT_FALSE(sphere);
    EXPECT_EQ(sphere.error().code, loom::Error::Code::InvalidMeshLayout);

    const auto cube = loom::geometry::tryMakeCube({});
    ASSERT_TRUE(cube);
    EXPECT_FALSE(cube->indices.empty());
}

TEST(BuiltinMeshes, TryPrimitiveReportsUnknownType) {
    loom::geometry::PrimitiveOptions options;
    options.type = static_cast<loom::geometry::PrimitiveType>(255);
    const auto result = loom::geometry::tryMakePrimitive(options);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, loom::Error::Code::InvalidMeshLayout);

    const auto sphere = loom::geometry::tryMakePrimitive(
        loom::geometry::PrimitiveOptions{
            .type = loom::geometry::PrimitiveType::Sphere,
            .radius = 0.0f});
    ASSERT_FALSE(sphere);
}

TEST(BuiltinMeshes, UnifiedFactoryCreatesCubeAndCircle) {
    const loom::MeshData cube = loom::geometry::makePrimitive(
        loom::geometry::PrimitiveType::Cube);
    EXPECT_EQ(cube.indices.size(), 36u);
    EXPECT_EQ(cube.layout.stride, 32u);
    EXPECT_EQ(cube.layout.attributes.size(), 3u);

    loom::geometry::PrimitiveOptions circle_options;
    circle_options.type = loom::geometry::PrimitiveType::Circle;
    circle_options.radius = 2.0f;
    circle_options.segments = 8;
    const loom::MeshData circle =
        loom::geometry::makePrimitive(circle_options);
    ASSERT_TRUE(static_cast<bool>(circle.validate()));
    EXPECT_EQ(circle.vertex_data.size(), 9u * 32u);
    EXPECT_EQ(circle.indices.size(), 8u * 3u);
    EXPECT_NEAR(circle.local_bounds.max.x, 2.0f, 1e-5f);
    EXPECT_NEAR(circle.local_bounds.max.z, 2.0f, 1e-5f);
}

TEST(BuiltinMeshes, UnifiedFactoryCreatesSphereCylinderAndCone) {
    loom::geometry::PrimitiveOptions sphere_options;
    sphere_options.type = loom::geometry::PrimitiveType::Sphere;
    sphere_options.radius = 1.5f;
    sphere_options.segments = 16;
    sphere_options.rings = 8;
    const loom::MeshData sphere =
        loom::geometry::makePrimitive(sphere_options);
    ASSERT_TRUE(static_cast<bool>(sphere.validate()));
    EXPECT_EQ(sphere.vertex_data.size(), 17u * 9u * 32u);
    EXPECT_NEAR(sphere.local_bounds.max.y, 1.5f, 1e-4f);

    loom::geometry::PrimitiveOptions cylinder_options;
    cylinder_options.type = loom::geometry::PrimitiveType::Cylinder;
    cylinder_options.radius = 0.75f;
    cylinder_options.height = 2.0f;
    cylinder_options.segments = 12;
    const loom::MeshData cylinder =
        loom::geometry::makePrimitive(cylinder_options);
    ASSERT_TRUE(static_cast<bool>(cylinder.validate()));
    EXPECT_NEAR(cylinder.local_bounds.min.y, -1.0f, 1e-5f);
    EXPECT_NEAR(cylinder.local_bounds.max.y, 1.0f, 1e-5f);

    loom::geometry::PrimitiveOptions cone_options;
    cone_options.type = loom::geometry::PrimitiveType::Cone;
    cone_options.radius = 0.75f;
    cone_options.height = 2.0f;
    cone_options.segments = 12;
    const loom::MeshData cone =
        loom::geometry::makePrimitive(cone_options);
    ASSERT_TRUE(static_cast<bool>(cone.validate()));
    EXPECT_NEAR(cone.local_bounds.min.y, -1.0f, 1e-5f);
    EXPECT_NEAR(cone.local_bounds.max.y, 1.0f, 1e-5f);
}

TEST(BuiltinMeshes, UnifiedFactoryRejectsUnknownType) {
    loom::geometry::PrimitiveOptions options;
    options.type = static_cast<loom::geometry::PrimitiveType>(255);
    const loom::MeshData mesh =
        loom::geometry::makePrimitive(options);
    EXPECT_TRUE(mesh.layout.attributes.empty());
    EXPECT_TRUE(mesh.indices.empty());
}

TEST(Geometry, QuadMatchesSingleCellPlane) {
    const loom::MeshData quad = loom::geometry::makeQuad(
        loom::geometry::QuadOptions{.width = 3.0f, .depth = 2.0f});
    ASSERT_TRUE(static_cast<bool>(quad.validate()));
    EXPECT_EQ(quad.vertex_data.size(), 4u * 32u);
    EXPECT_EQ(quad.indices.size(), 6u);
    EXPECT_NEAR(quad.local_bounds.max.x, 1.5f, 1e-5f);
    EXPECT_NEAR(quad.local_bounds.max.z, 1.0f, 1e-5f);
}

TEST(Geometry, EllipseUsesSeparateRadii) {
    const loom::MeshData ellipse = loom::geometry::makeEllipse(
        loom::geometry::EllipseOptions{
            .radius_x = 2.0f, .radius_z = 0.5f, .segments = 16});
    ASSERT_TRUE(static_cast<bool>(ellipse.validate()));
    EXPECT_EQ(ellipse.vertex_data.size(), 17u * 32u);
    EXPECT_EQ(ellipse.indices.size(), 16u * 3u);
    EXPECT_NEAR(ellipse.local_bounds.max.x, 2.0f, 1e-5f);
    EXPECT_NEAR(ellipse.local_bounds.max.z, 0.5f, 1e-5f);
}

TEST(Geometry, TorusHasExpectedTopologyAndBounds) {
    const loom::MeshData torus = loom::geometry::makeTorus(
        loom::geometry::TorusOptions{
            .major_radius = 2.0f,
            .minor_radius = 0.25f,
            .major_segments = 12,
            .minor_segments = 8});
    ASSERT_TRUE(static_cast<bool>(torus.validate()));
    EXPECT_EQ(torus.vertex_data.size(), 13u * 9u * 32u);
    EXPECT_EQ(torus.indices.size(), 12u * 8u * 6u);
    EXPECT_NEAR(torus.local_bounds.max.x, 2.25f, 1e-4f);
    EXPECT_NEAR(torus.local_bounds.max.y, 0.25f, 1e-4f);
    EXPECT_NEAR(torus.local_bounds.min.y, -0.25f, 1e-4f);
}

TEST(Geometry, UnifiedFactoryCreatesQuadEllipseAndTorus) {
    loom::geometry::PrimitiveOptions quad_options;
    quad_options.type = loom::geometry::PrimitiveType::Quad;
    quad_options.width = 2.0f;
    quad_options.depth = 4.0f;
    const loom::MeshData quad =
        loom::geometry::makePrimitive(quad_options);
    ASSERT_TRUE(static_cast<bool>(quad.validate()));
    EXPECT_NEAR(quad.local_bounds.max.x, 1.0f, 1e-5f);
    EXPECT_NEAR(quad.local_bounds.max.z, 2.0f, 1e-5f);

    loom::geometry::PrimitiveOptions ellipse_options;
    ellipse_options.type = loom::geometry::PrimitiveType::Ellipse;
    ellipse_options.radius_x = 1.5f;
    ellipse_options.radius_z = 0.75f;
    ellipse_options.segments = 12;
    const loom::MeshData ellipse =
        loom::geometry::makePrimitive(ellipse_options);
    ASSERT_TRUE(static_cast<bool>(ellipse.validate()));
    EXPECT_NEAR(ellipse.local_bounds.max.x, 1.5f, 1e-5f);
    EXPECT_NEAR(ellipse.local_bounds.max.z, 0.75f, 1e-5f);

    loom::geometry::PrimitiveOptions torus_options;
    torus_options.type = loom::geometry::PrimitiveType::Torus;
    torus_options.major_radius = 1.0f;
    torus_options.minor_radius = 0.2f;
    torus_options.major_segments = 8;
    torus_options.minor_segments = 8;
    const loom::MeshData torus =
        loom::geometry::makePrimitive(torus_options);
    ASSERT_TRUE(static_cast<bool>(torus.validate()));
    EXPECT_NEAR(torus.local_bounds.max.x, 1.2f, 1e-4f);
    EXPECT_NEAR(torus.local_bounds.max.y, 0.2f, 1e-4f);
}

TEST(Geometry, TryFactoriesReportInvalidEllipseAndTorus) {
    const auto ellipse = loom::geometry::tryMakeEllipse(
        loom::geometry::EllipseOptions{.radius_x = 0.0f});
    ASSERT_FALSE(ellipse);
    EXPECT_EQ(ellipse.error().code, loom::Error::Code::InvalidMeshLayout);

    const auto torus = loom::geometry::tryMakeTorus(
        loom::geometry::TorusOptions{.minor_radius = 0.0f});
    ASSERT_FALSE(torus);
    EXPECT_EQ(torus.error().code, loom::Error::Code::InvalidMeshLayout);
}
