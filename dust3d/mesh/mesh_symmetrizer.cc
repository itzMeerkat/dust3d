/*
 *  Copyright (c) 2016-2026 Jeremy HU <jeremy-at-dust3d dot org>. All rights reserved.
 *
 *  Permission is hereby granted, free of charge, to any person obtaining a copy
 *  of this software and associated documentation files (the "Software"), to deal
 *  in the Software without restriction, including without limitation the rights
 *  to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 *  copies of the Software, and to permit persons to whom the Software is
 *  furnished to do so, subject to the following conditions:
 *
 *  The above copyright notice and this permission notice shall be included in all
 *  copies or substantial portions of the Software.
 *
 *  THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 *  IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 *  FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 *  AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 *  LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 *  OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 *  SOFTWARE.
 */
#include <algorithm>
#include <cmath>
#include <dust3d/mesh/mesh_symmetrizer.h>
#include <map>
#include <utility>

namespace dust3d {

void MeshSymmetrizer::symmetrizeHalfMesh(std::vector<Vector3>& vertices,
    std::vector<std::vector<size_t>>& triangles,
    bool keepPositiveX,
    double planeEpsilon)
{
    if (vertices.empty() || triangles.empty())
        return;

    const double sign = keepPositiveX ? 1.0 : -1.0;

    std::vector<double> signedDistances(vertices.size());
    for (size_t i = 0; i < vertices.size(); ++i) {
        double d = sign * vertices[i].x();
        if (std::fabs(d) <= planeEpsilon)
            d = 0.0;
        signedDistances[i] = d;
    }

    std::vector<Vector3> clippedVertices;
    clippedVertices.reserve(vertices.size());
    std::vector<size_t> vertexRemap(vertices.size(), static_cast<size_t>(-1));
    std::vector<bool> isBoundaryVertex;

    auto ensureOriginalVertex = [&](size_t oldIndex) -> size_t {
        if (vertexRemap[oldIndex] != static_cast<size_t>(-1))
            return vertexRemap[oldIndex];
        Vector3 v = vertices[oldIndex];
        bool onPlane = (signedDistances[oldIndex] == 0.0);
        if (onPlane)
            v.setX(0.0);
        size_t newIndex = clippedVertices.size();
        clippedVertices.push_back(v);
        isBoundaryVertex.push_back(onPlane);
        vertexRemap[oldIndex] = newIndex;
        return newIndex;
    };

    std::map<std::pair<size_t, size_t>, size_t> edgeIntersectionCache;
    auto intersectEdge = [&](size_t a, size_t b) -> size_t {
        if (signedDistances[a] == 0.0)
            return ensureOriginalVertex(a);
        if (signedDistances[b] == 0.0)
            return ensureOriginalVertex(b);

        std::pair<size_t, size_t> key = a < b ? std::make_pair(a, b) : std::make_pair(b, a);
        auto it = edgeIntersectionCache.find(key);
        if (it != edgeIntersectionCache.end())
            return it->second;

        double da = signedDistances[a];
        double db = signedDistances[b];
        double t = da / (da - db);
        t = std::max(0.0, std::min(1.0, t));
        const Vector3& va = vertices[a];
        const Vector3& vb = vertices[b];
        Vector3 p(
            0.0,
            va.y() + (vb.y() - va.y()) * t,
            va.z() + (vb.z() - va.z()) * t);
        size_t newIndex = clippedVertices.size();
        clippedVertices.push_back(p);
        isBoundaryVertex.push_back(true);
        edgeIntersectionCache.emplace(key, newIndex);
        return newIndex;
    };

    std::vector<std::vector<size_t>> halfTriangles;
    halfTriangles.reserve(triangles.size());

    for (const auto& tri : triangles) {
        if (tri.size() != 3)
            continue;
        size_t i0 = tri[0];
        size_t i1 = tri[1];
        size_t i2 = tri[2];
        if (i0 >= vertices.size() || i1 >= vertices.size() || i2 >= vertices.size())
            continue;

        // Skip faces completely on the discarded side or coplanar on x = 0 (internal caps)
        if (signedDistances[i0] <= 0.0 && signedDistances[i1] <= 0.0 && signedDistances[i2] <= 0.0)
            continue;

        // Fast path: completely on the kept side (>= 0, with at least one strictly > 0)
        if (signedDistances[i0] >= 0.0 && signedDistances[i1] >= 0.0 && signedDistances[i2] >= 0.0) {
            size_t n0 = ensureOriginalVertex(i0);
            size_t n1 = ensureOriginalVertex(i1);
            size_t n2 = ensureOriginalVertex(i2);
            if (n0 != n1 && n1 != n2 && n2 != n0)
                halfTriangles.push_back({ n0, n1, n2 });
            continue;
        }

        // Sutherland-Hodgman polygon clip against signedDistance >= 0
        size_t poly[4];
        size_t polySize = 0;
        const size_t input[3] = { i0, i1, i2 };
        for (int e = 0; e < 3; ++e) {
            size_t a = input[e];
            size_t b = input[(e + 1) % 3];
            double da = signedDistances[a];
            double db = signedDistances[b];
            bool aIn = (da >= 0.0);
            bool bIn = (db >= 0.0);

            if (aIn && bIn) {
                poly[polySize++] = ensureOriginalVertex(b);
            } else if (aIn && !bIn) {
                if (da > 0.0)
                    poly[polySize++] = intersectEdge(a, b);
            } else if (!aIn && bIn) {
                if (db > 0.0)
                    poly[polySize++] = intersectEdge(a, b);
                poly[polySize++] = ensureOriginalVertex(b);
            }
        }

        // Deduplicate consecutive identical indices (can happen if a vertex lies on x = 0)
        size_t deduped[4];
        size_t dedupedSize = 0;
        for (size_t k = 0; k < polySize; ++k) {
            if (dedupedSize == 0 || poly[k] != deduped[dedupedSize - 1])
                deduped[dedupedSize++] = poly[k];
        }
        if (dedupedSize > 1 && deduped[dedupedSize - 1] == deduped[0])
            --dedupedSize;

        if (dedupedSize == 3) {
            halfTriangles.push_back({ deduped[0], deduped[1], deduped[2] });
        } else if (dedupedSize == 4) {
            halfTriangles.push_back({ deduped[0], deduped[1], deduped[2] });
            halfTriangles.push_back({ deduped[0], deduped[2], deduped[3] });
        }
    }

    if (clippedVertices.empty() || halfTriangles.empty())
        return;

    // Build mirrored side, welding vertices on x = 0
    const size_t halfVertexCount = clippedVertices.size();
    clippedVertices.reserve(halfVertexCount * 2);
    std::vector<size_t> mirrorMap(halfVertexCount);
    for (size_t i = 0; i < halfVertexCount; ++i) {
        if (isBoundaryVertex[i]) {
            mirrorMap[i] = i;
        } else {
            Vector3 v = clippedVertices[i];
            mirrorMap[i] = clippedVertices.size();
            clippedVertices.emplace_back(-v.x(), v.y(), v.z());
        }
    }

    const size_t halfTriangleCount = halfTriangles.size();
    halfTriangles.reserve(halfTriangleCount * 2);
    for (size_t i = 0; i < halfTriangleCount; ++i) {
        const auto& tri = halfTriangles[i];
        size_t m0 = mirrorMap[tri[2]];
        size_t m1 = mirrorMap[tri[1]];
        size_t m2 = mirrorMap[tri[0]];
        if (m0 != m1 && m1 != m2 && m2 != m0)
            halfTriangles.push_back({ m0, m1, m2 });
    }

    vertices = std::move(clippedVertices);
    triangles = std::move(halfTriangles);
}

}
