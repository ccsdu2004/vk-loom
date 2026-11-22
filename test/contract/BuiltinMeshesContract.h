#pragma once

#include <gtest/gtest.h>

#include <loom_ext/geometry/Primitives.h>

#include <string>
#include <utility>
#include <variant>

TEST(BuiltinMeshes, TriangleDefaultsToPositionsOnly) {
    const auto triangle =
        loom::geometry::makeTriangle(loom::geometry::TriangleOptions{});
    ASSERT_TRUE(triangle);
    ASSERT_TRUE(static_cast<bool>(triangle->validate()));
    EXPECT_EQ(triangle->layout.stride, 12u);
    EXPECT_EQ(triangle->layout.attributes.size(), 1u);
    EXPECT_EQ(triangle->indices.size(), 3u);
    EXPECT_NEAR(triangle->local_bounds.min.y, -0.5f, 1e-5f);
    EXPECT_NEAR(triangle->local_bounds.max.y, 0.5f, 1e-5f);
}

TEST(BuiltinMeshes, TriangleCanDisableNormalsAndTexcoords) {
    const auto triangle = loom::geometry::makeTriangle(
        loom::geometry::TriangleOptions{
            .with_normals = false, .with_texcoords = false});
    ASSERT_TRUE(triangle);
    EXPECT_EQ(triangle->layout.stride, 12u);
    EXPECT_EQ(triangle->layout.attributes.size(), 1u);

    const auto normals_only = loom::geometry::makeTriangle(
        loom::geometry::TriangleOptions{
            .with_normals = true, .with_texcoords = false});
    ASSERT_TRUE(normals_only);
    EXPECT_EQ(normals_only->layout.stride, 24u);

    const auto texcoords_only = loom::geometry::makeTriangle(
        loom::geometry::TriangleOptions{
            .with_normals = false, .with_texcoords = true});
    ASSERT_TRUE(texcoords_only);
    EXPECT_EQ(texcoords_only->layout.stride, 20u);
}

TEST(BuiltinMeshes, CubeHasPerFaceNormals) {
    const auto cube =
        loom::geometry::makeCube(loom::geometry::CubeOptions{});
    ASSERT_TRUE(cube);
    ASSERT_TRUE(static_cast<bool>(cube->validate()));
    EXPECT_EQ(cube->vertex_data.size(), 24u * 32u);
    EXPECT_EQ(cube->indices.size(), 36u);
    EXPECT_EQ(cube->layout.stride, 32u);
}

TEST(BuiltinMeshes, CubeOptionsControlNormalsAndTexcoords) {
    const auto cube = loom::geometry::makeCube(
        loom::geometry::CubeOptions{
            .size = 2.0f, .with_normals = false, .with_texcoords = true});
    ASSERT_TRUE(cube);
    EXPECT_EQ(cube->layout.stride, 20u);
    EXPECT_EQ(cube->layout.attributes.size(), 2u);
    EXPECT_NEAR(cube->local_bounds.min.x, -1.0f, 1e-5f);
    EXPECT_NEAR(cube->local_bounds.max.x, 1.0f, 1e-5f);
}

TEST(BuiltinMeshes, PlaneHasGridAndTexcoords) {
    const auto plane = loom::geometry::makePlane(
        loom::geometry::PlaneOptions{
            .width = 4.0f, .depth = 2.0f, .segments_x = 3,
            .segments_z = 2});
    ASSERT_TRUE(plane);
    ASSERT_TRUE(static_cast<bool>(plane->validate()));
    EXPECT_EQ(plane->layout.stride, 32u);
    EXPECT_EQ(plane->layout.attributes.size(), 3u);
    EXPECT_EQ(plane->vertex_data.size(), 12u * 32u);
    EXPECT_EQ(plane->indices.size(), 3u * 2u * 6u);
    EXPECT_NEAR(plane->local_bounds.min.x, -2.0f, 1e-5f);
    EXPECT_NEAR(plane->local_bounds.max.x, 2.0f, 1e-5f);
    EXPECT_NEAR(plane->local_bounds.min.z, -1.0f, 1e-5f);
    EXPECT_NEAR(plane->local_bounds.max.z, 1.0f, 1e-5f);
}

TEST(BuiltinMeshes, CircleHasFanTopology) {
    const auto circle = loom::geometry::makeCircle(
        loom::geometry::CircleOptions{.radius = 1.0f, .segments = 12});
    ASSERT_TRUE(circle);
    ASSERT_TRUE(static_cast<bool>(circle->validate()));
    EXPECT_EQ(circle->vertex_data.size(), 13u * 32u);
    EXPECT_EQ(circle->indices.size(), 12u * 3u);
    EXPECT_NEAR(circle->local_bounds.max.x, 1.0f, 1e-5f);
    EXPECT_NEAR(circle->local_bounds.max.z, 1.0f, 1e-5f);
}

TEST(BuiltinMeshes, CircleCanDisableNormalsAndTexcoords) {
    const auto circle = loom::geometry::makeCircle(
        loom::geometry::CircleOptions{
            .radius = 1.0f, .segments = 12, .with_normals = false,
            .with_texcoords = false});
    ASSERT_TRUE(circle);
    EXPECT_EQ(circle->layout.stride, 12u);
    EXPECT_EQ(circle->layout.attributes.size(), 1u);
}

TEST(BuiltinMeshes, SphereHasExpectedTopology) {
    const auto sphere = loom::geometry::makeSphere(
        loom::geometry::SphereOptions{
            .radius = 2.0f, .segments = 16, .rings = 8});
    ASSERT_TRUE(sphere);
    ASSERT_TRUE(static_cast<bool>(sphere->validate()));
    EXPECT_EQ(sphere->layout.stride, 32u);
    EXPECT_EQ(sphere->vertex_data.size(), 17u * 9u * 32u);
    EXPECT_EQ(sphere->indices.size(), 16u * 8u * 6u);
    EXPECT_NEAR(sphere->local_bounds.min.x, -2.0f, 1e-4f);
    EXPECT_NEAR(sphere->local_bounds.max.y, 2.0f, 1e-4f);
    EXPECT_NEAR(sphere->local_bounds.max.z, 2.0f, 1e-4f);
}

TEST(BuiltinMeshes, SphereCanDisableTexcoords) {
    const auto sphere = loom::geometry::makeSphere(
        loom::geometry::SphereOptions{
            .radius = 1.0f, .segments = 8, .rings = 4,
            .with_texcoords = false});
    ASSERT_TRUE(sphere);
    EXPECT_EQ(sphere->layout.stride, 24u);
    EXPECT_EQ(sphere->layout.attributes.size(), 2u);
}

TEST(BuiltinMeshes, CylinderAndConeValidate) {
    const auto cylinder = loom::geometry::makeCylinder(
        loom::geometry::CylinderOptions{
            .radius = 1.0f, .height = 3.0f, .segments = 16});
    ASSERT_TRUE(cylinder);
    ASSERT_TRUE(static_cast<bool>(cylinder->validate()));
    EXPECT_FALSE(cylinder->indices.empty());
    EXPECT_NEAR(cylinder->local_bounds.min.y, -1.5f, 1e-5f);
    EXPECT_NEAR(cylinder->local_bounds.max.y, 1.5f, 1e-5f);

    const auto cone = loom::geometry::makeCone(
        loom::geometry::ConeOptions{
            .radius = 1.0f, .height = 2.0f, .segments = 16});
    ASSERT_TRUE(cone);
    ASSERT_TRUE(static_cast<bool>(cone->validate()));
    EXPECT_FALSE(cone->indices.empty());
    EXPECT_NEAR(cone->local_bounds.min.y, -1.0f, 1e-5f);
    EXPECT_NEAR(cone->local_bounds.max.y, 1.0f, 1e-5f);
}

TEST(BuiltinMeshes, InvalidOptionsReturnFieldSpecificErrors) {
    const auto sphere = loom::geometry::makeSphere(
        loom::geometry::SphereOptions{.radius = 0.0f});
    ASSERT_FALSE(sphere);
    EXPECT_EQ(sphere.error().code,
              loom::geometry::GeometryErrorCode::InvalidRadius);
    EXPECT_NE(sphere.error().message.find("radius"), std::string::npos);

    const auto cube =
        loom::geometry::makeCube(loom::geometry::CubeOptions{.size = 0.0f});
    ASSERT_FALSE(cube);
    EXPECT_EQ(cube.error().code,
              loom::geometry::GeometryErrorCode::InvalidSize);
    EXPECT_NE(cube.error().message.find("size"), std::string::npos);

    const auto plane = loom::geometry::makePlane(
        loom::geometry::PlaneOptions{.segments_x = 0});
    ASSERT_FALSE(plane);
    EXPECT_EQ(plane.error().code,
              loom::geometry::GeometryErrorCode::InvalidSegmentsX);
    EXPECT_NE(plane.error().message.find("segments_x"), std::string::npos);

    const auto ellipse = loom::geometry::makeEllipse(
        loom::geometry::EllipseOptions{.radius_x = 0.0f});
    ASSERT_FALSE(ellipse);
    EXPECT_EQ(ellipse.error().code,
              loom::geometry::GeometryErrorCode::InvalidRadiusX);

    const auto torus = loom::geometry::makeTorus(
        loom::geometry::TorusOptions{
            .major_radius = 1.0f, .minor_radius = 1.0f});
    ASSERT_FALSE(torus);
    EXPECT_EQ(torus.error().code,
              loom::geometry::GeometryErrorCode::InvalidMinorRadius);
    EXPECT_NE(torus.error().message.find("minor_radius"),
              std::string::npos);
}

TEST(BuiltinMeshes, PrimitiveTypeMatchesVariantAlternative) {
    using namespace loom::geometry;
    EXPECT_EQ(primitiveType(PrimitiveSpec{TriangleOptions{}}),
              PrimitiveType::Triangle);
    EXPECT_EQ(primitiveType(PrimitiveSpec{QuadOptions{}}),
              PrimitiveType::Quad);
    EXPECT_EQ(primitiveType(PrimitiveSpec{CubeOptions{}}),
              PrimitiveType::Cube);
    EXPECT_EQ(primitiveType(PrimitiveSpec{PlaneOptions{}}),
              PrimitiveType::Plane);
    EXPECT_EQ(primitiveType(PrimitiveSpec{CircleOptions{}}),
              PrimitiveType::Circle);
    EXPECT_EQ(primitiveType(PrimitiveSpec{EllipseOptions{}}),
              PrimitiveType::Ellipse);
    EXPECT_EQ(primitiveType(PrimitiveSpec{SphereOptions{}}),
              PrimitiveType::Sphere);
    EXPECT_EQ(primitiveType(PrimitiveSpec{CylinderOptions{}}),
              PrimitiveType::Cylinder);
    EXPECT_EQ(primitiveType(PrimitiveSpec{ConeOptions{}}),
              PrimitiveType::Cone);
    EXPECT_EQ(primitiveType(PrimitiveSpec{TorusOptions{}}),
              PrimitiveType::Torus);
}

TEST(BuiltinMeshes, UnifiedFactoryDispatchesVariant) {
    const auto cube = loom::geometry::makePrimitive(
        loom::geometry::PrimitiveSpec{loom::geometry::CubeOptions{}});
    ASSERT_TRUE(cube);
    EXPECT_EQ(cube->indices.size(), 36u);
    EXPECT_EQ(cube->layout.stride, 32u);

    const auto circle = loom::geometry::makePrimitive(
        loom::geometry::PrimitiveSpec{
            loom::geometry::CircleOptions{.radius = 2.0f, .segments = 8}});
    ASSERT_TRUE(circle);
    ASSERT_TRUE(static_cast<bool>(circle->validate()));
    EXPECT_EQ(circle->vertex_data.size(), 9u * 32u);
    EXPECT_EQ(circle->indices.size(), 8u * 3u);
    EXPECT_NEAR(circle->local_bounds.max.x, 2.0f, 1e-5f);

    const auto sphere = loom::geometry::makePrimitive(
        loom::geometry::PrimitiveSpec{
            loom::geometry::SphereOptions{
                .radius = 1.5f, .segments = 16, .rings = 8}});
    ASSERT_TRUE(sphere);
    EXPECT_EQ(sphere->vertex_data.size(), 17u * 9u * 32u);
    EXPECT_NEAR(sphere->local_bounds.max.y, 1.5f, 1e-4f);

    const auto cylinder = loom::geometry::makePrimitive(
        loom::geometry::PrimitiveSpec{
            loom::geometry::CylinderOptions{
                .radius = 0.75f, .height = 2.0f, .segments = 12}});
    ASSERT_TRUE(cylinder);
    EXPECT_NEAR(cylinder->local_bounds.min.y, -1.0f, 1e-5f);

    const auto cone = loom::geometry::makePrimitive(
        loom::geometry::PrimitiveSpec{
            loom::geometry::ConeOptions{
                .radius = 0.75f, .height = 2.0f, .segments = 12}});
    ASSERT_TRUE(cone);
    EXPECT_NEAR(cone->local_bounds.max.y, 1.0f, 1e-5f);
}

TEST(BuiltinMeshes, UnifiedFactoryReportsInvalidFields) {
    const auto sphere = loom::geometry::makePrimitive(
        loom::geometry::PrimitiveSpec{
            loom::geometry::SphereOptions{.radius = 0.0f}});
    ASSERT_FALSE(sphere);
    EXPECT_EQ(sphere.error().code,
              loom::geometry::GeometryErrorCode::InvalidRadius);
}

TEST(Geometry, QuadIsExactlyOneCell) {
    const auto quad = loom::geometry::makeQuad(
        loom::geometry::QuadOptions{.width = 3.0f, .depth = 2.0f});
    ASSERT_TRUE(quad);
    ASSERT_TRUE(static_cast<bool>(quad->validate()));
    EXPECT_EQ(quad->vertex_data.size(), 4u * 32u);
    EXPECT_EQ(quad->indices.size(), 6u);
    EXPECT_EQ(quad->layout.stride, 32u);
    EXPECT_NEAR(quad->local_bounds.max.x, 1.5f, 1e-5f);
    EXPECT_NEAR(quad->local_bounds.max.z, 1.0f, 1e-5f);
}

TEST(Geometry, QuadOptionsControlNormalsAndTexcoords) {
    const auto quad = loom::geometry::makeQuad(
        loom::geometry::QuadOptions{
            .width = 2.0f, .depth = 1.0f, .with_normals = false,
            .with_texcoords = true});
    ASSERT_TRUE(quad);
    EXPECT_EQ(quad->layout.stride, 20u);
    EXPECT_EQ(quad->layout.attributes.size(), 2u);
    EXPECT_EQ(quad->indices.size(), 6u);

    const auto invalid = loom::geometry::makeQuad(
        loom::geometry::QuadOptions{.width = 0.0f});
    ASSERT_FALSE(invalid);
    EXPECT_EQ(invalid.error().code,
              loom::geometry::GeometryErrorCode::InvalidWidth);
}

TEST(Geometry, EllipseUsesSeparateRadii) {
    const auto ellipse = loom::geometry::makeEllipse(
        loom::geometry::EllipseOptions{
            .radius_x = 2.0f, .radius_z = 0.5f, .segments = 16});
    ASSERT_TRUE(ellipse);
    ASSERT_TRUE(static_cast<bool>(ellipse->validate()));
    EXPECT_EQ(ellipse->vertex_data.size(), 17u * 32u);
    EXPECT_EQ(ellipse->indices.size(), 16u * 3u);
    EXPECT_NEAR(ellipse->local_bounds.max.x, 2.0f, 1e-5f);
    EXPECT_NEAR(ellipse->local_bounds.max.z, 0.5f, 1e-5f);
}

TEST(Geometry, EllipseCanDisableNormals) {
    const auto ellipse = loom::geometry::makeEllipse(
        loom::geometry::EllipseOptions{
            .radius_x = 2.0f, .radius_z = 0.5f, .segments = 16,
            .with_normals = false});
    ASSERT_TRUE(ellipse);
    EXPECT_EQ(ellipse->layout.stride, 20u);
}

TEST(Geometry, TorusHasExpectedTopologyAndBounds) {
    const auto torus = loom::geometry::makeTorus(
        loom::geometry::TorusOptions{
            .major_radius = 2.0f,
            .minor_radius = 0.25f,
            .major_segments = 12,
            .minor_segments = 8});
    ASSERT_TRUE(torus);
    ASSERT_TRUE(static_cast<bool>(torus->validate()));
    EXPECT_EQ(torus->vertex_data.size(), 13u * 9u * 32u);
    EXPECT_EQ(torus->indices.size(), 12u * 8u * 6u);
    EXPECT_NEAR(torus->local_bounds.max.x, 2.25f, 1e-4f);
    EXPECT_NEAR(torus->local_bounds.max.y, 0.25f, 1e-4f);
    EXPECT_NEAR(torus->local_bounds.min.y, -0.25f, 1e-4f);
}

TEST(Geometry, TorusCanDisableTexcoords) {
    const auto torus = loom::geometry::makeTorus(
        loom::geometry::TorusOptions{
            .major_radius = 1.0f, .minor_radius = 0.2f,
            .major_segments = 8, .minor_segments = 8,
            .with_texcoords = false});
    ASSERT_TRUE(torus);
    EXPECT_EQ(torus->layout.stride, 24u);
}

TEST(Geometry, UnifiedFactoryCreatesQuadEllipseAndTorus) {
    const auto quad = loom::geometry::makePrimitive(
        loom::geometry::PrimitiveSpec{
            loom::geometry::QuadOptions{.width = 2.0f, .depth = 4.0f}});
    ASSERT_TRUE(quad);
    EXPECT_EQ(quad->indices.size(), 6u);
    EXPECT_NEAR(quad->local_bounds.max.x, 1.0f, 1e-5f);
    EXPECT_NEAR(quad->local_bounds.max.z, 2.0f, 1e-5f);

    const auto ellipse = loom::geometry::makePrimitive(
        loom::geometry::PrimitiveSpec{
            loom::geometry::EllipseOptions{
                .radius_x = 1.5f, .radius_z = 0.75f, .segments = 12}});
    ASSERT_TRUE(ellipse);
    EXPECT_NEAR(ellipse->local_bounds.max.x, 1.5f, 1e-5f);
    EXPECT_NEAR(ellipse->local_bounds.max.z, 0.75f, 1e-5f);

    const auto torus = loom::geometry::makePrimitive(
        loom::geometry::PrimitiveSpec{
            loom::geometry::TorusOptions{
                .major_radius = 1.0f, .minor_radius = 0.2f,
                .major_segments = 8, .minor_segments = 8}});
    ASSERT_TRUE(torus);
    EXPECT_NEAR(torus->local_bounds.max.x, 1.2f, 1e-4f);
    EXPECT_NEAR(torus->local_bounds.max.y, 0.2f, 1e-4f);
}
