/*
 *  Copyright (c) 2016-2022 Jeremy HU <jeremy-at-dust3d dot org>. All rights reserved. 
 *
 *  Permission is hereby granted, free of charge, to any person obtaining a copy
 *  of this software and associated documentation files (the "Software"), to deal
 *  in the Software without restriction, including without limitation the rights
 *  to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 *  copies of the Software, and to permit persons to whom the Software is
 *  furnished to do so, subject to the following conditions:

 *  The above copyright notice and this permission notice shall be included in all
 *  copies or substantial portions of the Software.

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
#include <dust3d/base/debug.h>
#include <dust3d/mesh/base_normal.h>
#include <dust3d/mesh/section_remesher.h>
#include <dust3d/mesh/tube_mesh_builder.h>

namespace dust3d {

TubeMeshBuilder::TubeMeshBuilder(const BuildParameters& buildParameters, std::vector<MeshNode>&& nodes, bool isCircle)
    : m_buildParameters(buildParameters)
    , m_nodes(std::move(nodes))
    , m_isCircle(isCircle)
{
}

const Vector3& TubeMeshBuilder::generatedBaseNormal() const
{
    return m_generatedBaseNormal;
}

const std::vector<Vector3>& TubeMeshBuilder::generatedVertices() const
{
    return m_generatedVertices;
}

const std::vector<Uuid>& TubeMeshBuilder::generatedVertexSources() const
{
    return m_generatedVertexSources;
}

const std::vector<std::vector<size_t>>& TubeMeshBuilder::generatedFaces() const
{
    return m_generatedFaces;
}

const std::vector<std::vector<Vector2>>& TubeMeshBuilder::generatedFaceUvs() const
{
    return m_generatedFaceUvs;
}

void TubeMeshBuilder::applyRoundEnd()
{
    if (m_isCircle || m_buildParameters.capsOpen)
        return;

    if (m_nodes.size() <= 1)
        return;

    if (m_buildParameters.frontEndRounded) {
        auto newNode = m_nodes.front();
        newNode.radius *= 0.5;
        newNode.origin += (m_nodes[0].origin - m_nodes[1].origin).normalized() * newNode.radius;
        m_nodes.insert(m_nodes.begin(), newNode);
    }

    if (m_buildParameters.backEndRounded) {
        auto newNode = m_nodes.back();
        newNode.radius *= 0.5;
        newNode.origin += (m_nodes[m_nodes.size() - 1].origin - m_nodes[m_nodes.size() - 2].origin).normalized() * newNode.radius;
        m_nodes.emplace_back(newNode);
    }
}

void TubeMeshBuilder::turnSingleNodeToTube()
{
    if (1 != m_nodes.size())
        return;

    const size_t activeCutFaceSize = !m_nodes.front().cutFace.empty()
        ? m_nodes.front().cutFace.size()
        : m_buildParameters.cutFace.size();
    size_t subdivTimes = ((activeCutFaceSize + 3) / 4) - 1;

    if (0 == subdivTimes) {
        std::vector<MeshNode> interpolatedNodes;
        MeshNode frontNode = m_nodes.front();
        frontNode.origin = m_nodes.front().origin + Vector3(0.0, m_nodes.front().radius, 0.0);
        interpolatedNodes.push_back(frontNode);
        MeshNode backNode = m_nodes.front();
        backNode.origin = m_nodes.front().origin - Vector3(0.0, m_nodes.front().radius, 0.0);
        interpolatedNodes.push_back(backNode);
        m_nodes = std::move(interpolatedNodes);
        return;
    }

    std::vector<MeshNode> interpolatedNodes;
    double stepY = 0.45;
    for (auto y = stepY; y < 1.0; y += stepY) {
        auto moveY = m_nodes.front().radius * y;
        MeshNode node = m_nodes.front();
        node.origin = m_nodes.front().origin + Vector3(0.0, 0.0, moveY);
        node.radius = std::sqrt(std::pow(m_nodes.front().radius, 2.0) - std::pow(moveY, 2.0));
        interpolatedNodes.push_back(node);
    }
    std::reverse(interpolatedNodes.begin(), interpolatedNodes.end());
    interpolatedNodes.push_back(m_nodes.front());
    for (auto y = stepY; y < 1.0; y += stepY) {
        auto moveY = m_nodes.front().radius * y;
        MeshNode node = m_nodes.front();
        node.origin = m_nodes.front().origin - Vector3(0.0, 0.0, moveY);
        node.radius = std::sqrt(std::pow(m_nodes.front().radius, 2.0) - std::pow(moveY, 2.0));
        interpolatedNodes.push_back(node);
    }
    m_nodes = std::move(interpolatedNodes);
}

bool TubeMeshBuilder::applyInterpolation(size_t maxNodes)
{
    if (m_nodes.empty() || m_nodes.size() > maxNodes)
        return false;

    // Preflight the whole tube before allocating interpolated nodes. In particular,
    // never convert NaN, infinity or an unbounded quotient to size_t (#184).
    std::vector<size_t> segmentCounts(m_nodes.size(), 1);
    size_t nodeCount = m_nodes.size();
    for (size_t j = 1; j < m_nodes.size(); ++j) {
        size_t i = j - 1;
        double distance = (m_nodes[i].origin - m_nodes[j].origin).length();
        double radiusDistance = m_nodes[i].radius + m_nodes[j].radius;
        if (!std::isfinite(distance) || !std::isfinite(radiusDistance))
            return false;
        if (!m_buildParameters.interpolationEnabled || distance < radiusDistance)
            continue;
        // (a span that is a whole number of ring spacings long gets that many whatever float
        // error its position on the canvas brings)
        double segments = std::floor(distance / radiusDistance + 1e-6);
        if (!std::isfinite(segments) || segments > static_cast<double>(maxNodes - nodeCount + 1))
            return false;
        segmentCounts[j] = static_cast<size_t>(segments);
        nodeCount += segmentCounts[j] - 1;
    }

    std::vector<MeshNode> interpolatedNodes;
    interpolatedNodes.reserve(nodeCount);
    interpolatedNodes.push_back(m_nodes.front());
    for (size_t j = 1; j < m_nodes.size(); ++j) {
        size_t i = j - 1;
        size_t segments = segmentCounts[j];
        for (size_t k = 1; k < segments; ++k) {
            double ratio = static_cast<double>(k) / segments;
            MeshNode newNode;
            newNode.origin = m_nodes[i].origin * (1.0 - ratio) + m_nodes[j].origin * ratio;
            newNode.radius = m_nodes[i].radius * (1.0 - ratio) + m_nodes[j].radius * ratio;
            newNode.sourceId = (ratio < 0.5) ? m_nodes[i].sourceId : m_nodes[j].sourceId;
            newNode.deformWidth = m_nodes[i].deformWidth * (1.0 - ratio) + m_nodes[j].deformWidth * ratio;
            newNode.deformThickness = m_nodes[i].deformThickness * (1.0 - ratio) + m_nodes[j].deformThickness * ratio;
            newNode.cutRotation = m_nodes[i].cutRotation * (1.0 - ratio) + m_nodes[j].cutRotation * ratio;
            if (!m_nodes[i].cutFace.empty() && m_nodes[i].cutFace.size() == m_nodes[j].cutFace.size()) {
                newNode.cutFace.resize(m_nodes[i].cutFace.size());
                for (size_t p = 0; p < newNode.cutFace.size(); ++p)
                    newNode.cutFace[p] = m_nodes[i].cutFace[p] * (1.0 - ratio) + m_nodes[j].cutFace[p] * ratio;
            }
            interpolatedNodes.push_back(newNode);
        }
        interpolatedNodes.push_back(m_nodes[j]);
    }

    m_nodes = std::move(interpolatedNodes);
    return true;
}

bool TubeMeshBuilder::preprocessNodes()
{
    // Bound the ring geometry this tube can generate (nodes x cut face points).
    // Legitimate tubes stay in the low thousands of vertices; 256k keeps a single
    // pathological part to roughly tens of megabytes across the builder and the
    // mesh generator caches, instead of gigabytes.
    constexpr size_t maxTubeNodes = 65536;
    constexpr size_t maxTubeRingVertices = 262144;
    // Rounded ends add one ring at each end after interpolation.
    constexpr size_t roundEndRings = 2;
    size_t cutFaceSize = m_buildParameters.cutFace.size();
    if (cutFaceSize < 3) {
        dust3dDebug << "Tube cut face has too few points:" << cutFaceSize;
        return false;
    }
    for (const auto& node : m_nodes) {
        if (node.cutFace.empty())
            continue;
        if (node.cutFace.size() < 3) {
            dust3dDebug << "Node cut face has too few points:" << node.cutFace.size();
            return false;
        }
        cutFaceSize = std::max(cutFaceSize, node.cutFace.size());
    }
    const size_t nodesByVertexBudget = maxTubeRingVertices / cutFaceSize;
    if (nodesByVertexBudget < 2 + roundEndRings) {
        dust3dDebug << "Tube cut face has too many points:" << cutFaceSize;
        return false;
    }
    const size_t maxNodes = std::min(maxTubeNodes, nodesByVertexBudget) - roundEndRings;
    if (m_nodes.empty() || m_nodes.size() > maxNodes) {
        dust3dDebug << "Tube node count out of range:" << m_nodes.size();
        return false;
    }
    if (!std::isfinite(m_buildParameters.deformWidth) || !std::isfinite(m_buildParameters.deformThickness)
        || !std::isfinite(m_buildParameters.baseNormalRotation)) {
        dust3dDebug << "Tube deform or rotation parameter is not finite";
        return false;
    }
    for (const auto& point : m_buildParameters.cutFace) {
        if (!std::isfinite(point.x()) || !std::isfinite(point.y())) {
            dust3dDebug << "Tube cut face point is not finite";
            return false;
        }
    }
    for (const auto& node : m_nodes) {
        if (!std::isfinite(node.radius) || node.radius <= 0.0
            || !std::isfinite(node.origin.x()) || !std::isfinite(node.origin.y()) || !std::isfinite(node.origin.z())
            || !std::isfinite(node.deformWidth) || !std::isfinite(node.deformThickness)
            || !std::isfinite(node.cutRotation)) {
            dust3dDebug << "Tube node has invalid radius or position, radius:" << node.radius;
            return false;
        }
        for (const auto& point : node.cutFace) {
            if (!std::isfinite(point.x()) || !std::isfinite(point.y())) {
                dust3dDebug << "Node cut face point is not finite";
                return false;
            }
        }
    }
    normalizePerNodeCutFaces();
    turnSingleNodeToTube();
    if (m_buildParameters.cornerBevelEnabled && !applyCornerBevel(maxNodes)) {
        dust3dDebug << "Tube corner bevel would exceed" << maxNodes << "nodes";
        return false;
    }
    if (!applyInterpolation(maxNodes)) {
        dust3dDebug << "Tube interpolation would exceed" << maxNodes << "nodes";
        return false;
    }
    applyRoundEnd();
    return true;
}

bool TubeMeshBuilder::applyCornerBevel(size_t maxNodes)
{
    const size_t n = m_nodes.size();
    if (n < 3)
        return true;

    constexpr double kPi = 3.14159265358979323846;
    constexpr double kMinTurnAngle = 35.0 * (kPi / 180.0);
    constexpr double kMaxTurnAngle = 175.0 * (kPi / 180.0);

    std::vector<size_t> segments(n, 0);
    std::vector<double> setbacks(n, 0.0);
    std::vector<double> turnAngles(n, 0.0);
    std::vector<Vector3> inDirs(n);
    std::vector<Vector3> outDirs(n);
    std::vector<Vector3> bendAxes(n);
    std::vector<double> inLens(n, 0.0);
    std::vector<double> outLens(n, 0.0);

    const size_t startIdx = m_isCircle ? 0 : 1;
    const size_t endIdx = m_isCircle ? n : (n - 1);
    for (size_t i = startIdx; i < endIdx; ++i) {
        size_t prevIdx = (i + n - 1) % n;
        size_t nextIdx = (i + 1) % n;
        Vector3 inVec = m_nodes[i].origin - m_nodes[prevIdx].origin;
        Vector3 outVec = m_nodes[nextIdx].origin - m_nodes[i].origin;
        double lenIn = inVec.length();
        double lenOut = outVec.length();
        if (lenIn < 1e-6 || lenOut < 1e-6)
            continue;

        Vector3 tIn = inVec / lenIn;
        Vector3 tOut = outVec / lenOut;
        Vector3 crossAxis = Vector3::crossProduct(tIn, tOut);
        if (crossAxis.lengthSquared() < 1e-10)
            continue;

        double dot = std::clamp(Vector3::dotProduct(tIn, tOut), -1.0, 1.0);
        double alpha = std::acos(dot);
        if (alpha <= kMinTurnAngle || alpha >= kMaxTurnAngle)
            continue;

        size_t seg = (alpha > 95.0 * (kPi / 180.0)) ? 3 : 2;
        double miterTan = std::min(std::tan(alpha * 0.5), 2.5);
        double d = std::min(m_nodes[i].radius * miterTan, 0.45 * std::min(lenIn, lenOut));
        if (d < 1e-5)
            continue;

        segments[i] = seg;
        setbacks[i] = d;
        turnAngles[i] = alpha;
        inDirs[i] = tIn;
        outDirs[i] = tOut;
        bendAxes[i] = crossAxis.normalized();
        inLens[i] = lenIn;
        outLens[i] = lenOut;
    }

    const size_t edgeCount = m_isCircle ? n : (n - 1);
    for (size_t i = 0; i < edgeCount; ++i) {
        size_t nextIdx = (i + 1) % n;
        if (setbacks[i] <= 0.0 && setbacks[nextIdx] <= 0.0)
            continue;
        double edgeLen = (m_nodes[nextIdx].origin - m_nodes[i].origin).length();
        double sumSetback = setbacks[i] + setbacks[nextIdx];
        if (sumSetback > 0.9 * edgeLen && sumSetback > 1e-9) {
            double scale = (0.9 * edgeLen) / sumSetback;
            setbacks[i] *= scale;
            setbacks[nextIdx] *= scale;
        }
    }

    size_t extraNodes = 0;
    for (size_t i = 0; i < n; ++i) {
        if (segments[i] >= 2 && setbacks[i] >= 1e-5)
            extraNodes += segments[i];
        else
            segments[i] = 0;
    }
    if (0 == extraNodes)
        return true;
    if (n + extraNodes > maxNodes)
        return true;

    auto lerpNode = [](const MeshNode& a, const MeshNode& b, double t, const Uuid& sourceId) {
        MeshNode out;
        out.origin = a.origin * (1.0 - t) + b.origin * t;
        out.radius = a.radius * (1.0 - t) + b.radius * t;
        out.sourceId = sourceId;
        out.deformWidth = a.deformWidth * (1.0 - t) + b.deformWidth * t;
        out.deformThickness = a.deformThickness * (1.0 - t) + b.deformThickness * t;
        out.cutRotation = a.cutRotation * (1.0 - t) + b.cutRotation * t;
        if (!a.cutFace.empty() && a.cutFace.size() == b.cutFace.size()) {
            out.cutFace.resize(a.cutFace.size());
            for (size_t p = 0; p < out.cutFace.size(); ++p)
                out.cutFace[p] = a.cutFace[p] * (1.0 - t) + b.cutFace[p] * t;
        }
        return out;
    };

    std::vector<MeshNode> beveledNodes;
    beveledNodes.reserve(n + extraNodes);
    for (size_t i = 0; i < n; ++i) {
        if (segments[i] < 2) {
            beveledNodes.push_back(m_nodes[i]);
            continue;
        }
        size_t prevIdx = (i + n - 1) % n;
        size_t nextIdx = (i + 1) % n;
        const MeshNode& corner = m_nodes[i];
        double d = setbacks[i];
        double alpha = turnAngles[i];
        double tanHalf = std::tan(alpha * 0.5);
        double arcRadius = (tanHalf > 1e-6) ? (d / tanHalf) : 0.0;
        if (arcRadius < 1e-5) {
            beveledNodes.push_back(corner);
            continue;
        }

        double ratioIn = std::clamp(d / inLens[i], 0.0, 0.5);
        double ratioOut = std::clamp(d / outLens[i], 0.0, 0.5);
        MeshNode entryNode = lerpNode(corner, m_nodes[prevIdx], ratioIn, corner.sourceId);
        MeshNode exitNode = lerpNode(corner, m_nodes[nextIdx], ratioOut, corner.sourceId);

        const Vector3& axis = bendAxes[i];
        Vector3 n0 = Vector3::crossProduct(axis, inDirs[i]).normalized();
        Vector3 p0 = corner.origin - inDirs[i] * d;
        Vector3 arcCenter = p0 + n0 * arcRadius;

        size_t seg = segments[i];
        for (size_t k = 0; k <= seg; ++k) {
            double u = static_cast<double>(k) / static_cast<double>(seg);
            double theta = alpha * u;
            Vector3 nK = n0.rotated(axis, theta).normalized();

            MeshNode sample = (u <= 0.5)
                ? lerpNode(entryNode, corner, u * 2.0, corner.sourceId)
                : lerpNode(corner, exitNode, (u - 0.5) * 2.0, corner.sourceId);
            sample.origin = arcCenter - nK * arcRadius;
            sample.bendInwardDir = nK;
            sample.bendMaxInwardExtent = 0.92 * arcRadius;
            beveledNodes.push_back(std::move(sample));
        }
    }

    m_nodes = std::move(beveledNodes);
    return true;
}

std::vector<Vector2> TubeMeshBuilder::resampleCutFaceByPerimeter(const std::vector<Vector2>& polygon, size_t targetCount)
{
    if (polygon.size() < 3 || targetCount < 3 || polygon.size() == targetCount)
        return polygon;

    const size_t n = polygon.size();
    std::vector<double> cumLen(n + 1, 0.0);
    for (size_t i = 0; i < n; ++i)
        cumLen[i + 1] = cumLen[i] + (polygon[(i + 1) % n] - polygon[i]).length();

    const double totalLen = cumLen[n];
    if (totalLen <= 1e-12)
        return std::vector<Vector2>(targetCount, polygon.front());

    std::vector<Vector2> result;
    result.reserve(targetCount);
    size_t seg = 0;
    for (size_t k = 0; k < targetCount; ++k) {
        double s = (totalLen * static_cast<double>(k)) / static_cast<double>(targetCount);
        while (seg + 1 < n && cumLen[seg + 1] < s)
            ++seg;
        double segLen = cumLen[seg + 1] - cumLen[seg];
        double localT = (segLen > 1e-12) ? std::clamp((s - cumLen[seg]) / segLen, 0.0, 1.0) : 0.0;
        const Vector2& a = polygon[seg];
        const Vector2& b = polygon[(seg + 1) % n];
        result.emplace_back(a + (b - a) * localT);
    }
    return result;
}

void TubeMeshBuilder::normalizePerNodeCutFaces()
{
    bool hasPerNodeCutFace = false;
    size_t targetCount = m_buildParameters.cutFace.size();
    for (const auto& node : m_nodes) {
        if (!node.cutFace.empty()) {
            hasPerNodeCutFace = true;
            targetCount = std::max(targetCount, node.cutFace.size());
        }
    }
    if (!hasPerNodeCutFace)
        return;

    targetCount = std::max<size_t>(3, targetCount);

    auto signedArea = [](const std::vector<Vector2>& poly) {
        double area = 0.0;
        for (size_t i = 0; i < poly.size(); ++i) {
            const Vector2& p0 = poly[i];
            const Vector2& p1 = poly[(i + 1) % poly.size()];
            area += p0.x() * p1.y() - p1.x() * p0.y();
        }
        return 0.5 * area;
    };

    double refArea = signedArea(m_buildParameters.cutFace);
    for (auto& node : m_nodes) {
        std::vector<Vector2> src = node.cutFace.empty() ? m_buildParameters.cutFace : node.cutFace;
        double area = signedArea(src);
        if (std::fabs(refArea) > 1e-12 && std::fabs(area) > 1e-12 && (area * refArea) < 0.0)
            std::reverse(src.begin(), src.end());
        node.cutFace = resampleCutFaceByPerimeter(src, targetCount);
    }

    for (size_t i = 1; i < m_nodes.size(); ++i) {
        const auto& prev = m_nodes[i - 1].cutFace;
        auto& curr = m_nodes[i].cutFace;
        size_t bestShift = 0;
        double bestDistSq = std::numeric_limits<double>::max();
        for (size_t shift = 0; shift < targetCount; ++shift) {
            double distSq = 0.0;
            for (size_t k = 0; k < targetCount; ++k)
                distSq += (prev[k] - curr[(k + shift) % targetCount]).lengthSquared();
            if (distSq < bestDistSq) {
                bestDistSq = distSq;
                bestShift = shift;
            }
        }
        if (bestShift != 0)
            std::rotate(curr.begin(), curr.begin() + bestShift, curr.end());
    }
}

void TubeMeshBuilder::buildNodePositionAndDirections()
{
    m_nodePositions.resize(m_nodes.size());
    for (size_t i = 0; i < m_nodes.size(); ++i)
        m_nodePositions[i] = m_nodes[i].origin;

    std::vector<Vector3> rawDirections;
    rawDirections.resize(m_nodePositions.size());
    m_nodeForwardDistances.resize(m_nodePositions.size());
    m_nodeForwardDirections.resize(m_nodePositions.size());
    if (m_nodePositions.size() >= 2) {
        if (m_isCircle) {
            for (size_t i = 0; i < m_nodePositions.size(); ++i) {
                size_t j = (i + 1) % m_nodePositions.size();
                rawDirections[i] = (m_nodePositions[j] - m_nodePositions[i]);
                m_nodeForwardDistances[i] = rawDirections[i].length();
                rawDirections[i].normalize();
            }
            for (size_t i = 0; i < m_nodePositions.size(); ++i) {
                size_t j = (i + 1) % m_nodePositions.size();
                Vector3 bisector = rawDirections[i] + rawDirections[j];
                m_nodeForwardDirections[j] = (bisector.lengthSquared() > 1e-10) ? bisector.normalized() : rawDirections[i];
            }
        } else {
            for (size_t j = 1; j < m_nodePositions.size(); ++j) {
                size_t i = j - 1;
                rawDirections[i] = (m_nodePositions[j] - m_nodes[i].origin);
                m_nodeForwardDistances[i] = rawDirections[i].length();
                rawDirections[i].normalize();
            }
            rawDirections[rawDirections.size() - 1] = rawDirections[rawDirections.size() - 2];
            m_nodeForwardDirections.front() = rawDirections.front();
            for (size_t j = 1; j + 1 < m_nodePositions.size(); ++j) {
                size_t i = j - 1;
                Vector3 bisector = rawDirections[i] + rawDirections[j];
                m_nodeForwardDirections[j] = (bisector.lengthSquared() > 1e-10) ? bisector.normalized() : rawDirections[i];
            }
            m_nodeForwardDirections.back() = rawDirections.back();
        }
    }
}

void TubeMeshBuilder::buildNodeFrames()
{
    const size_t nodeCount = m_nodePositions.size();
    m_nodeFrameUs.resize(nodeCount);
    if (0 == nodeCount)
        return;

    auto fallbackOrthogonal = [](const Vector3& tangent) {
        Vector3 ref = (std::abs(tangent.x()) < 0.9) ? Vector3(1.0, 0.0, 0.0) : Vector3(0.0, 1.0, 0.0);
        return Vector3::crossProduct(tangent, ref).normalized();
    };

    const Vector3& t0 = m_nodeForwardDirections[0];
    Vector3 u0 = m_generatedBaseNormal - t0 * Vector3::dotProduct(m_generatedBaseNormal, t0);
    if (u0.lengthSquared() < 1e-8)
        u0 = fallbackOrthogonal(t0);
    else
        u0.normalize();
    m_nodeFrameUs[0] = u0;

    auto transportFrame = [&fallbackOrthogonal](const Vector3& uPrev, const Vector3& tPrev, const Vector3& tCurr) {
        Vector3 axis = Vector3::crossProduct(tPrev, tCurr);
        Vector3 u = uPrev;
        if (axis.lengthSquared() > 1e-12) {
            double dot = std::clamp(Vector3::dotProduct(tPrev, tCurr), -1.0, 1.0);
            u = uPrev.rotated(axis.normalized(), std::acos(dot));
        }
        u = u - tCurr * Vector3::dotProduct(u, tCurr);
        if (u.lengthSquared() < 1e-8)
            return fallbackOrthogonal(tCurr);
        return u.normalized();
    };

    for (size_t i = 1; i < nodeCount; ++i) {
        m_nodeFrameUs[i] = transportFrame(m_nodeFrameUs[i - 1], m_nodeForwardDirections[i - 1], m_nodeForwardDirections[i]);
    }

    if (m_isCircle && nodeCount >= 3) {
        Vector3 uClosing = transportFrame(m_nodeFrameUs.back(), m_nodeForwardDirections.back(), t0);
        Vector3 v0 = Vector3::crossProduct(t0, m_nodeFrameUs[0]).normalized();
        double closingTwist = std::atan2(Vector3::dotProduct(uClosing, v0), Vector3::dotProduct(uClosing, m_nodeFrameUs[0]));
        for (size_t i = 1; i < nodeCount; ++i) {
            m_nodeFrameUs[i] = m_nodeFrameUs[i].rotated(m_nodeForwardDirections[i],
                -closingTwist * (static_cast<double>(i) / static_cast<double>(nodeCount))).normalized();
        }
    }
}

std::vector<Vector3> TubeMeshBuilder::buildCutFaceVertices(const Vector3& origin,
    const std::vector<Vector2>& cutFace,
    double radius,
    const Vector3& forwardDirection,
    const Vector3& frameU,
    double nodeDeformWidth,
    double nodeDeformThickness,
    double nodeCutRotation,
    const Vector3& bendInwardDir,
    double bendMaxInwardExtent)
{
    std::vector<Vector3> cutFaceVertices(cutFace.size());
    Vector3 u = frameU.rotated(-forwardDirection, m_buildParameters.baseNormalRotation + nodeCutRotation);
    Vector3 v = Vector3::crossProduct(forwardDirection, u).normalized();
    u = Vector3::crossProduct(v, forwardDirection).normalized();
    auto uFactor = u * radius * m_buildParameters.deformWidth * nodeDeformWidth;
    auto vFactor = v * radius * m_buildParameters.deformThickness * nodeDeformThickness;
    if (m_buildParameters.deformUnified) {
        if (!Math::isEqual(m_buildParameters.deformWidth, 1.0)) {
            uFactor *= m_maxNodeRadius / radius;
        }
        if (!Math::isEqual(m_buildParameters.deformThickness, 1.0)) {
            vFactor *= m_maxNodeRadius / radius;
        }
    }
    std::vector<Vector3> offsets(cutFace.size());
    for (size_t i = 0; i < cutFace.size(); ++i) {
        const auto& t = cutFace[i];
        offsets[i] = uFactor * t.x() + vFactor * t.y();
    }
    if (bendMaxInwardExtent > 0.0 && bendInwardDir.lengthSquared() > 1e-8) {
        Vector3 inDir = bendInwardDir - forwardDirection * Vector3::dotProduct(bendInwardDir, forwardDirection);
        if (inDir.lengthSquared() > 1e-8) {
            inDir.normalize();
            double maxProj = 0.0;
            for (const auto& off : offsets)
                maxProj = std::max(maxProj, Vector3::dotProduct(off, inDir));
            if (maxProj > bendMaxInwardExtent && maxProj > 1e-8) {
                double inwardScale = bendMaxInwardExtent / maxProj;
                for (auto& off : offsets) {
                    double proj = Vector3::dotProduct(off, inDir);
                    if (proj > 0.0)
                        off -= inDir * (proj * (1.0 - inwardScale));
                }
            }
        }
    }
    for (size_t i = 0; i < cutFace.size(); ++i) {
        cutFaceVertices[i] = origin + offsets[i];
    }
    return cutFaceVertices;
}

void TubeMeshBuilder::build()
{
    if (!preprocessNodes())
        return;

    buildNodePositionAndDirections();

    for (const auto& it : m_nodes)
        m_maxNodeRadius = std::max(m_maxNodeRadius, it.radius);

    m_generatedBaseNormal = m_isCircle ? BaseNormal::calculateCircleBaseNormal(m_nodePositions) : BaseNormal::calculateTubeBaseNormal(m_nodePositions);
    buildNodeFrames();

    // Prepare V of UV for cap
    double vOffsetBecauseOfFrontCap = 0.0;
    double vTubeRatio = 1.0;
    if (!m_isCircle) {
        double totalTubeLength = 0.0;
        for (const auto& it : m_nodeForwardDistances)
            totalTubeLength += it;
        double totalLength = m_nodes.front().radius + totalTubeLength + m_nodes.back().radius;
        vTubeRatio = totalTubeLength / totalLength;
        vOffsetBecauseOfFrontCap = m_nodes.front().radius / totalLength;
    }
    auto tubeUv = [=](const Vector2& uv) {
        return Vector2(uv[0], uv[1] * vTubeRatio + vOffsetBecauseOfFrontCap);
    };

    // Build all vertex Positions
    std::vector<std::vector<Vector3>> cutFaceVertexPositions;
    for (size_t i = 0; i < m_nodePositions.size(); ++i) {
        const auto& activeCutFace = m_nodes[i].cutFace.empty() ? m_buildParameters.cutFace : m_nodes[i].cutFace;
        cutFaceVertexPositions.emplace_back(buildCutFaceVertices(m_nodePositions[i],
            activeCutFace,
            m_nodes[i].radius,
            m_nodeForwardDirections[i],
            m_nodeFrameUs[i],
            m_nodes[i].deformWidth,
            m_nodes[i].deformThickness,
            m_nodes[i].cutRotation,
            m_nodes[i].bendInwardDir,
            m_nodes[i].bendMaxInwardExtent));
    }

    // Build all vertex Uvs
    auto cutFaceVertexPositionsForUv = cutFaceVertexPositions;
    for (size_t n = 0; n < cutFaceVertexPositionsForUv.size(); ++n) {
        cutFaceVertexPositionsForUv[n].push_back(cutFaceVertexPositions[n].front());
    }
    std::vector<std::vector<Vector2>> cutFaceVertexUvs(cutFaceVertexPositionsForUv.size());
    std::vector<double> maxUs(cutFaceVertexPositionsForUv.size(), 0.0);
    std::vector<double> maxVs(cutFaceVertexPositionsForUv.front().size(), 0.0);
    for (size_t n = 0; n < cutFaceVertexPositionsForUv.size(); ++n) {
        const auto& cutFaceVertices = cutFaceVertexPositionsForUv[n];
        double offsetU = 0;
        if (n > 0) {
            size_t m = n - 1;
            for (size_t i = 0; i < cutFaceVertices.size(); ++i) {
                maxVs[i] += (cutFaceVertexPositionsForUv[n][i] - cutFaceVertexPositionsForUv[m][i]).length();
            }
        }
        std::vector<Vector2> uvCoords = { Vector2 { offsetU, maxVs[0] } };
        for (size_t j = 1; j < cutFaceVertices.size(); ++j) {
            size_t i = j - 1;
            offsetU += (cutFaceVertices[j] - cutFaceVertices[i]).length();
            uvCoords.push_back({ offsetU, maxVs[j] });
        }
        cutFaceVertexUvs[n] = uvCoords;
        maxUs[n] = offsetU;
    }
    for (size_t n = 0; n < cutFaceVertexUvs.size(); ++n) {
        for (size_t k = 0; k < cutFaceVertexUvs[n].size(); ++k) {
            cutFaceVertexUvs[n][k][0] /= std::max(maxUs[n], std::numeric_limits<double>::epsilon());
            cutFaceVertexUvs[n][k][1] /= std::max(maxVs[k], std::numeric_limits<double>::epsilon());
        }
    }

    // Generate vertex indices
    std::vector<std::vector<size_t>> cutFaceIndices(m_nodePositions.size());
    for (size_t i = 0; i < cutFaceVertexPositions.size(); ++i) {
        const auto& cutFaceVertices = cutFaceVertexPositions[i];
        cutFaceIndices[i].resize(cutFaceVertices.size());
        for (size_t k = 0; k < cutFaceVertices.size(); ++k) {
            cutFaceIndices[i][k] = m_generatedVertices.size();
            m_generatedVertices.emplace_back(cutFaceVertices[k]);
            m_generatedVertexSources.emplace_back(m_nodes[i].sourceId);
        }
    }

    // Generate faces
    for (size_t j = m_isCircle ? 0 : 1; j < cutFaceIndices.size(); ++j) {
        size_t i = (j + cutFaceIndices.size() - 1) % cutFaceIndices.size();
        const auto& cutFaceI = cutFaceIndices[i];
        const auto& cutFaceJ = cutFaceIndices[j];
        size_t halfSize = cutFaceI.size() / 2;
        for (size_t m = 0; m < halfSize; ++m) {
            size_t n = (m + 1) % cutFaceI.size();
            // KEEP QUAD ORDER TO MAKE THE TRIANLES NO CROSSING OVER ON EACH SIDE (1)
            // The following quad vertices should follow the order strictly,
            // This will group two points from I, and one point from J as a triangle in the later quad to triangles processing.
            // If not follow this order, the front triangle and back triangle maybe cross over because of not be parallel.
            m_generatedFaces.emplace_back(std::vector<size_t> {
                cutFaceI[m], cutFaceI[n], cutFaceJ[n], cutFaceJ[m] });
            m_generatedFaceUvs.emplace_back(std::vector<Vector2> {
                tubeUv(cutFaceVertexUvs[i][m]),
                tubeUv(cutFaceVertexUvs[i][m + 1]),
                tubeUv(cutFaceVertexUvs[j][m + 1]),
                tubeUv(cutFaceVertexUvs[j][m]) });
        }
        for (size_t m = halfSize; m < cutFaceI.size(); ++m) {
            size_t n = (m + 1) % cutFaceI.size();
            // KEEP QUAD ORDER TO MAKE THE TRIANLES NO CROSSING OVER ON EACH SIDE (2)
            // The following quad vertices should follow the order strictly,
            // This will group two points from I, and one point from J as a triangle in the later quad to triangles processing.
            // If not follow this order, the front triangle and back triangle maybe cross over because of not be parallel.
            m_generatedFaces.emplace_back(std::vector<size_t> {
                cutFaceJ[m], cutFaceI[m], cutFaceI[n], cutFaceJ[n] });
            m_generatedFaceUvs.emplace_back(std::vector<Vector2> {
                tubeUv(cutFaceVertexUvs[j][m]),
                tubeUv(cutFaceVertexUvs[i][m]),
                tubeUv(cutFaceVertexUvs[i][m + 1]),
                tubeUv(cutFaceVertexUvs[j][m + 1]) });
        }
    }
    if (!m_isCircle && !m_buildParameters.capsOpen) {
        addCap(cutFaceIndices.back(), vOffsetBecauseOfFrontCap + vTubeRatio, 1.0, false);
        addCap(cutFaceIndices.front(), vOffsetBecauseOfFrontCap, 0.0, true);
    }
}

void TubeMeshBuilder::addCap(const std::vector<size_t>& section, double ringV, double centerV, bool reverseU)
{
    std::vector<size_t> vertexIndices = section;
    std::vector<Vector3> ringVertices(vertexIndices.size());
    for (size_t i = 0; i < ringVertices.size(); ++i) {
        ringVertices[i] = m_generatedVertices[vertexIndices[i]];
    }
    SectionRemesher sectionRemesher(ringVertices, ringV, centerV);
    sectionRemesher.remesh();
    const std::vector<Vector3>& resultVertices = sectionRemesher.generatedVertices();
    for (size_t i = ringVertices.size(); i < resultVertices.size(); ++i) {
        vertexIndices.push_back(m_generatedVertices.size());
        m_generatedVertices.push_back(resultVertices[i]);
        m_generatedVertexSources.push_back(m_generatedVertexSources[vertexIndices[0]]);
    }
    for (const auto& it : sectionRemesher.generatedFaces()) {
        std::vector<size_t> newFace(it.size());
        for (size_t i = 0; i < it.size(); ++i)
            newFace[i] = vertexIndices[it[i]];
        m_generatedFaces.emplace_back(newFace);
        if (reverseU)
            std::reverse(m_generatedFaces.back().begin(), m_generatedFaces.back().end());
    }
    for (const auto& it : sectionRemesher.generatedFaceUvs()) {
        m_generatedFaceUvs.emplace_back(it);
        if (reverseU)
            std::reverse(m_generatedFaceUvs.back().begin(), m_generatedFaceUvs.back().end());
    }
}

}
