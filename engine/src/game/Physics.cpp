// Physics.cpp - corpos rígidos 2D. Algoritmo do Box2D-Lite (Erin Catto, licença zlib): colisão caixa-caixa por eixo
// separador + recorte da aresta incidente, impulsos sequenciais acumulados com warm starting, juntas por impulso.
// Acrescentado: bolas, quique (restituição), corpos cinemáticos (herói, plataformas), haste, corda e mola.
#include "Physics.h"

#include <algorithm>
#include <cmath>

namespace mg {
namespace phys {

namespace {

const float kAllowedPenetration = 0.5f;   // px: um pouco de sobreposição evita tremer
const float kBiasFactor = 0.2f;
const float kBounceThreshold = 40.f;      // px/s: abaixo disto não quica (evita tremer parado)

struct Rot {
    float c = 1, s = 0;
    explicit Rot(float a) : c(std::cos(a)), s(std::sin(a)) {}
    V2 col1() const { return {c, s}; }
    V2 col2() const { return {-s, c}; }
    V2 mul(V2 v) const { return {c * v.x - s * v.y, s * v.x + c * v.y}; }    // R * v
    V2 mulT(V2 v) const { return {c * v.x + s * v.y, -s * v.x + c * v.y}; }  // Rᵀ * v
};

enum Axis { FACE_A_X, FACE_A_Y, FACE_B_X, FACE_B_Y };
enum Edge : uint8_t { NO_EDGE = 0, EDGE1, EDGE2, EDGE3, EDGE4 };

struct Feature {
    uint8_t in1 = 0, out1 = 0, in2 = 0, out2 = 0;
    uint32_t value() const { return (uint32_t)in1 | (uint32_t)out1 << 8 | (uint32_t)in2 << 16 | (uint32_t)out2 << 24; }
};
struct ClipVertex {
    V2 v;
    Feature fp;
};

void flip(Feature& f) {
    std::swap(f.in1, f.in2);
    std::swap(f.out1, f.out2);
}

int clipSegmentToLine(ClipVertex out[2], const ClipVertex in[2], V2 normal, float offset, uint8_t clipEdge) {
    int n = 0;
    float d0 = dot(normal, in[0].v) - offset, d1 = dot(normal, in[1].v) - offset;
    if (d0 <= 0) out[n++] = in[0];
    if (d1 <= 0) out[n++] = in[1];
    if (d0 * d1 < 0) {
        float t = d0 / (d0 - d1);
        out[n].v = in[0].v + (in[1].v - in[0].v) * t;
        if (d0 > 0) {
            out[n].fp = in[0].fp;
            out[n].fp.in1 = clipEdge;
            out[n].fp.in2 = NO_EDGE;
        } else {
            out[n].fp = in[1].fp;
            out[n].fp.out1 = clipEdge;
            out[n].fp.out2 = NO_EDGE;
        }
        ++n;
    }
    return n;
}

void incidentEdge(ClipVertex c[2], V2 h, V2 pos, const Rot& R, V2 normal) {
    V2 n = -R.mulT(normal);
    if (std::fabs(n.x) > std::fabs(n.y)) {
        if (n.x > 0) {
            c[0].v = {h.x, -h.y}; c[0].fp.in2 = EDGE3; c[0].fp.out2 = EDGE4;
            c[1].v = {h.x, h.y};  c[1].fp.in2 = EDGE4; c[1].fp.out2 = EDGE1;
        } else {
            c[0].v = {-h.x, h.y};  c[0].fp.in2 = EDGE1; c[0].fp.out2 = EDGE2;
            c[1].v = {-h.x, -h.y}; c[1].fp.in2 = EDGE2; c[1].fp.out2 = EDGE3;
        }
    } else {
        if (n.y > 0) {
            c[0].v = {h.x, h.y};  c[0].fp.in2 = EDGE4; c[0].fp.out2 = EDGE1;
            c[1].v = {-h.x, h.y}; c[1].fp.in2 = EDGE1; c[1].fp.out2 = EDGE2;
        } else {
            c[0].v = {-h.x, -h.y}; c[0].fp.in2 = EDGE2; c[0].fp.out2 = EDGE3;
            c[1].v = {h.x, -h.y};  c[1].fp.in2 = EDGE3; c[1].fp.out2 = EDGE4;
        }
    }
    c[0].v = pos + R.mul(c[0].v);
    c[1].v = pos + R.mul(c[1].v);
}

int boxBox(const Body& A, const Body& B, Contact* out) {
    V2 hA = A.half, hB = B.half;
    Rot RA(A.angle), RB(B.angle);
    V2 dp = B.pos - A.pos;
    V2 dA = RA.mulT(dp), dB = RB.mulT(dp);
    // C = RAᵀ RB
    float c11 = RA.c * RB.c + RA.s * RB.s, c12 = -RA.c * RB.s + RA.s * RB.c;
    float c21 = -RA.s * RB.c + RA.c * RB.s, c22 = RA.s * RB.s + RA.c * RB.c;
    float a11 = std::fabs(c11), a12 = std::fabs(c12), a21 = std::fabs(c21), a22 = std::fabs(c22);
    V2 faceA{std::fabs(dA.x) - hA.x - (a11 * hB.x + a12 * hB.y), std::fabs(dA.y) - hA.y - (a21 * hB.x + a22 * hB.y)};
    if (faceA.x > 0 || faceA.y > 0) return 0;
    V2 faceB{std::fabs(dB.x) - (a11 * hA.x + a21 * hA.y) - hB.x, std::fabs(dB.y) - (a12 * hA.x + a22 * hA.y) - hB.y};
    if (faceB.x > 0 || faceB.y > 0) return 0;
    Axis axis = FACE_A_X;
    float sep = faceA.x;
    V2 normal = dA.x > 0 ? RA.col1() : -RA.col1();
    const float rel = 0.95f, abs = 0.01f;
    if (faceA.y > rel * sep + abs * hA.y) { axis = FACE_A_Y; sep = faceA.y; normal = dA.y > 0 ? RA.col2() : -RA.col2(); }
    if (faceB.x > rel * sep + abs * hB.x) { axis = FACE_B_X; sep = faceB.x; normal = dB.x > 0 ? RB.col1() : -RB.col1(); }
    if (faceB.y > rel * sep + abs * hB.y) { axis = FACE_B_Y; sep = faceB.y; normal = dB.y > 0 ? RB.col2() : -RB.col2(); }
    V2 frontN, sideN;
    ClipVertex inc[2];
    float front, negSide, posSide;
    uint8_t negEdge, posEdge;
    switch (axis) {
        case FACE_A_X: {
            frontN = normal; front = dot(A.pos, frontN) + hA.x; sideN = RA.col2();
            float side = dot(A.pos, sideN);
            negSide = -side + hA.y; posSide = side + hA.y; negEdge = EDGE3; posEdge = EDGE1;
            incidentEdge(inc, hB, B.pos, RB, frontN);
        } break;
        case FACE_A_Y: {
            frontN = normal; front = dot(A.pos, frontN) + hA.y; sideN = RA.col1();
            float side = dot(A.pos, sideN);
            negSide = -side + hA.x; posSide = side + hA.x; negEdge = EDGE2; posEdge = EDGE4;
            incidentEdge(inc, hB, B.pos, RB, frontN);
        } break;
        case FACE_B_X: {
            frontN = -normal; front = dot(B.pos, frontN) + hB.x; sideN = RB.col2();
            float side = dot(B.pos, sideN);
            negSide = -side + hB.y; posSide = side + hB.y; negEdge = EDGE3; posEdge = EDGE1;
            incidentEdge(inc, hA, A.pos, RA, frontN);
        } break;
        default: {
            frontN = -normal; front = dot(B.pos, frontN) + hB.y; sideN = RB.col1();
            float side = dot(B.pos, sideN);
            negSide = -side + hB.x; posSide = side + hB.x; negEdge = EDGE2; posEdge = EDGE4;
            incidentEdge(inc, hA, A.pos, RA, frontN);
        } break;
    }
    ClipVertex cp1[2], cp2[2];
    if (clipSegmentToLine(cp1, inc, -sideN, negSide, negEdge) < 2) return 0;
    if (clipSegmentToLine(cp2, cp1, sideN, posSide, posEdge) < 2) return 0;
    int n = 0;
    for (int i = 0; i < 2; ++i) {
        float s = dot(frontN, cp2[i].v) - front;
        if (s > 0) continue;
        out[n] = Contact();
        out[n].separation = s;
        out[n].normal = normal;
        out[n].pos = cp2[i].v - frontN * s;
        Feature f = cp2[i].fp;
        if (axis == FACE_B_X || axis == FACE_B_Y) flip(f);
        out[n].feature = f.value();
        ++n;
    }
    return n;
}

int circleCircle(const Body& A, const Body& B, Contact* out) {
    V2 d = B.pos - A.pos;
    float dist = len(d), r = A.half.x + B.half.x;
    if (dist > r) return 0;
    V2 n = dist > 1e-5f ? d * (1.f / dist) : V2(0, 1);
    out[0] = Contact();
    out[0].normal = n;
    out[0].separation = dist - r;
    out[0].pos = A.pos + n * (A.half.x + out[0].separation * 0.5f);
    out[0].feature = 1;
    return 1;
}

// A = caixa, B = bola. Normal da caixa para a bola.
int boxCircle(const Body& A, const Body& B, Contact* out) {
    Rot R(A.angle);
    V2 local = R.mulT(B.pos - A.pos);
    V2 h = A.half;
    V2 closest{std::max(-h.x, std::min(h.x, local.x)), std::max(-h.y, std::min(h.y, local.y))};
    bool inside = closest.x == local.x && closest.y == local.y;
    V2 nLocal;
    float sep;
    if (inside) {   // centro da bola dentro da caixa: sai pela face mais perto
        float dx = h.x - std::fabs(local.x), dy = h.y - std::fabs(local.y);
        if (dx < dy) { nLocal = {local.x > 0 ? 1.f : -1.f, 0}; closest.x = local.x > 0 ? h.x : -h.x; sep = -dx - B.half.x; }
        else { nLocal = {0, local.y > 0 ? 1.f : -1.f}; closest.y = local.y > 0 ? h.y : -h.y; sep = -dy - B.half.x; }
    } else {
        V2 d = local - closest;
        float dist = len(d);
        if (dist > B.half.x) return 0;
        nLocal = d * (1.f / std::max(dist, 1e-5f));
        sep = dist - B.half.x;
    }
    out[0] = Contact();
    out[0].normal = R.mul(nLocal);
    out[0].separation = sep;
    out[0].pos = A.pos + R.mul(closest);
    out[0].feature = 2;
    return 1;
}

void aabb(const Body& b, V2& lo, V2& hi) {
    float ex, ey;
    if (b.shape == Shape::Circle) {
        ex = ey = b.half.x;
    } else {
        float c = std::fabs(std::cos(b.angle)), s = std::fabs(std::sin(b.angle));
        ex = c * b.half.x + s * b.half.y;
        ey = s * b.half.x + c * b.half.y;
    }
    lo = {b.pos.x - ex, b.pos.y - ey};
    hi = {b.pos.x + ex, b.pos.y + ey};
}

} // namespace

int collide(const Body& a, const Body& b, Contact* out) {
    if (a.shape == Shape::Box && b.shape == Shape::Box) return boxBox(a, b, out);
    if (a.shape == Shape::Circle && b.shape == Shape::Circle) return circleCircle(a, b, out);
    if (a.shape == Shape::Box) return boxCircle(a, b, out);
    int n = boxCircle(b, a, out);   // bola contra caixa: inverte a normal (de a para b)
    for (int i = 0; i < n; ++i) out[i].normal = -out[i].normal;
    return n;
}

void Body::setMass(float density, float tile) {
    if (density <= 0 || kinematic) {
        mass = I = 0;
        invMass = invI = 0;
        return;
    }
    float t2 = tile * tile;
    if (shape == Shape::Circle) {
        float r = half.x;
        mass = density * 3.14159265f * r * r / t2;
        I = mass * r * r * 0.5f;
    } else {
        float w = half.x * 2, h = half.y * 2;
        mass = density * w * h / t2;
        I = mass * (w * w + h * h) / 12.f;
    }
    mass = std::max(mass, 1e-3f);
    invMass = 1.f / mass;
    I = std::max(I, 1e-3f);
    invI = fixedRotation ? 0 : 1.f / I;
}

int World::contactCount() const {
    int n = 0;
    for (auto& kv : arbiters_) n += kv.second.n;
    return n;
}

void World::broadphase() {
    for (auto& kv : arbiters_) kv.second.touched = false;
    const size_t n = bodies.size();
    std::vector<V2> lo(n), hi(n);
    for (size_t i = 0; i < n; ++i) aabb(bodies[i], lo[i], hi[i]);
    for (size_t i = 0; i < n; ++i) {
        const Body& bi = bodies[i];
        for (size_t j = i + 1; j < n; ++j) {
            const Body& bj = bodies[j];
            if (bi.invMass == 0 && bj.invMass == 0) continue;
            if (!(bi.mask & bj.layer) || !(bj.mask & bi.layer)) continue;
            if (lo[i].x > hi[j].x || lo[j].x > hi[i].x || lo[i].y > hi[j].y || lo[j].y > hi[i].y) continue;
            // Ordem estável pela chave: o mesmo par sempre na mesma ordem (warm starting).
            size_t a = bi.key < bj.key ? i : j, b = a == i ? j : i;
            Contact cs[2];
            int nc = collide(bodies[a], bodies[b], cs);
            auto key = std::make_pair(bodies[a].key, bodies[b].key);
            if (nc == 0) continue;
            Arbiter& ar = arbiters_[key];
            // Junta os contatos novos aos antigos com o mesmo "feature": aproveita os impulsos do passo anterior.
            Contact merged[2];
            for (int k = 0; k < nc; ++k) {
                merged[k] = cs[k];
                for (int o = 0; o < ar.n; ++o)
                    if (ar.c[o].feature == cs[k].feature) {
                        merged[k].Pn = ar.c[o].Pn;
                        merged[k].Pt = ar.c[o].Pt;
                    }
            }
            ar.a = (int)a;
            ar.b = (int)b;
            ar.n = nc;
            for (int k = 0; k < nc; ++k) ar.c[k] = merged[k];
            ar.friction = std::sqrt(bodies[a].friction * bodies[b].friction);
            ar.bounce = std::max(bodies[a].bounce, bodies[b].bounce);
            ar.touched = true;
        }
    }
    for (auto it = arbiters_.begin(); it != arbiters_.end();) {
        if (!it->second.touched) it = arbiters_.erase(it);
        else ++it;
    }
}

void World::preStep(Arbiter& ar, float invDt) {
    Body& b1 = bodies[(size_t)ar.a];
    Body& b2 = bodies[(size_t)ar.b];
    for (int i = 0; i < ar.n; ++i) {
        Contact& c = ar.c[i];
        V2 r1 = c.pos - b1.pos, r2 = c.pos - b2.pos;
        float rn1 = dot(r1, c.normal), rn2 = dot(r2, c.normal);
        float kN = b1.invMass + b2.invMass + b1.invI * (dot(r1, r1) - rn1 * rn1) + b2.invI * (dot(r2, r2) - rn2 * rn2);
        c.massNormal = kN > 0 ? 1.f / kN : 0;
        V2 t = cross(c.normal, 1.f);
        float rt1 = dot(r1, t), rt2 = dot(r2, t);
        float kT = b1.invMass + b2.invMass + b1.invI * (dot(r1, r1) - rt1 * rt1) + b2.invI * (dot(r2, r2) - rt2 * rt2);
        c.massTangent = kT > 0 ? 1.f / kT : 0;
        c.bias = -kBiasFactor * invDt * std::min(0.f, c.separation + kAllowedPenetration);
        // Quique: pela velocidade de aproximação antes de resolver.
        V2 dv = b2.vel + cross(b2.angVel, r2) - b1.vel - cross(b1.angVel, r1);
        float vn = dot(dv, c.normal);
        c.restitutionBias = (ar.bounce > 0 && vn < -kBounceThreshold) ? -ar.bounce * vn : 0;
        V2 P = c.normal * c.Pn + t * c.Pt;
        b1.vel -= P * b1.invMass;
        b1.angVel -= b1.invI * cross(r1, P);
        b2.vel += P * b2.invMass;
        b2.angVel += b2.invI * cross(r2, P);
    }
}

void World::applyImpulse(Arbiter& ar) {
    Body& b1 = bodies[(size_t)ar.a];
    Body& b2 = bodies[(size_t)ar.b];
    for (int i = 0; i < ar.n; ++i) {
        Contact& c = ar.c[i];
        V2 r1 = c.pos - b1.pos, r2 = c.pos - b2.pos;
        V2 dv = b2.vel + cross(b2.angVel, r2) - b1.vel - cross(b1.angVel, r1);
        float vn = dot(dv, c.normal);
        float dPn = c.massNormal * (-vn + std::max(c.bias, c.restitutionBias));
        float Pn0 = c.Pn;
        c.Pn = std::max(Pn0 + dPn, 0.f);
        dPn = c.Pn - Pn0;
        V2 Pn = c.normal * dPn;
        b1.vel -= Pn * b1.invMass;
        b1.angVel -= b1.invI * cross(r1, Pn);
        b2.vel += Pn * b2.invMass;
        b2.angVel += b2.invI * cross(r2, Pn);

        dv = b2.vel + cross(b2.angVel, r2) - b1.vel - cross(b1.angVel, r1);
        V2 t = cross(c.normal, 1.f);
        float vt = dot(dv, t);
        float dPt = c.massTangent * (-vt);
        float maxPt = ar.friction * c.Pn;
        float Pt0 = c.Pt;
        c.Pt = std::max(-maxPt, std::min(maxPt, Pt0 + dPt));
        dPt = c.Pt - Pt0;
        V2 Pt = t * dPt;
        b1.vel -= Pt * b1.invMass;
        b1.angVel -= b1.invI * cross(r1, Pt);
        b2.vel += Pt * b2.invMass;
        b2.angVel += b2.invI * cross(r2, Pt);
    }
}

namespace {
Body& worldBody() {
    static Body w;
    w.invMass = w.invI = 0;
    w.vel = {};
    w.angVel = 0;
    w.pos = {};
    w.angle = 0;
    return w;
}
} // namespace

void World::preJoint(Joint& j, float invDt, float dt) {
    Body& b1 = bodies[(size_t)j.a];
    Body& b2 = j.b >= 0 ? bodies[(size_t)j.b] : worldBody();
    j.rA = Rot(b1.angle).mul(j.localA);
    j.rB = j.b >= 0 ? Rot(b2.angle).mul(j.localB) : j.localB;   // no mundo: âncora = ponto fixo (pos do "corpo" = 0)
    V2 p1 = b1.pos + j.rA, p2 = b2.pos + j.rB;
    if (j.kind == JointKind::Hinge) {
        V2 r1 = j.rA, r2 = j.rB;
        float k11 = b1.invMass + b2.invMass + b1.invI * r1.y * r1.y + b2.invI * r2.y * r2.y;
        float k12 = -b1.invI * r1.x * r1.y - b2.invI * r2.x * r2.y;
        float k22 = b1.invMass + b2.invMass + b1.invI * r1.x * r1.x + b2.invI * r2.x * r2.x;
        float det = k11 * k22 - k12 * k12;
        det = det != 0 ? 1.f / det : 0;
        j.M[0] = det * k22; j.M[1] = -det * k12; j.M[2] = -det * k12; j.M[3] = det * k11;
        j.bias = (p2 - p1) * (-kBiasFactor * invDt);
        b1.vel -= j.P * b1.invMass;
        b1.angVel -= b1.invI * cross(r1, j.P);
        b2.vel += j.P * b2.invMass;
        b2.angVel += b2.invI * cross(r2, j.P);
        return;
    }
    V2 d = p2 - p1;
    float L = len(d);
    j.axis = L > 1e-4f ? d * (1.f / L) : V2(0, 1);
    float cr1 = cross(j.rA, j.axis), cr2 = cross(j.rB, j.axis);
    float k = b1.invMass + b2.invMass + b1.invI * cr1 * cr1 + b2.invI * cr2 * cr2;
    j.mass1d = k > 0 ? 1.f / k : 0;
    float C = L - j.length;
    j.active = !(j.kind == JointKind::Rope && C <= 0);
    if (!j.active) { j.P1d = 0; return; }
    if (j.kind == JointKind::Spring) {
        // Mola macia (Box2D: frequência e amortecimento viram gamma/beta).
        float m = j.mass1d;   // massa efetiva no eixo da mola
        float omega = std::sqrt(std::max(0.f, j.stiffness));
        float kk = m * omega * omega, c = 2.f * m * j.damping * omega;
        float gamma = dt * (c + dt * kk);
        gamma = gamma > 0 ? 1.f / gamma : 0;
        j.bias1d = C * dt * kk * gamma;
        j.mass1d = 1.f / (k + gamma);
        j.M[0] = gamma;   // guarda gamma
    } else {
        j.bias1d = -kBiasFactor * invDt * C;
        j.M[0] = 0;
    }
    V2 P = j.axis * j.P1d;
    b1.vel -= P * b1.invMass;
    b1.angVel -= b1.invI * cross(j.rA, P);
    b2.vel += P * b2.invMass;
    b2.angVel += b2.invI * cross(j.rB, P);
}

void World::applyJoint(Joint& j) {
    Body& b1 = bodies[(size_t)j.a];
    Body& b2 = j.b >= 0 ? bodies[(size_t)j.b] : worldBody();
    V2 dv = b2.vel + cross(b2.angVel, j.rB) - b1.vel - cross(b1.angVel, j.rA);
    V2 P;
    if (j.kind == JointKind::Hinge) {
        V2 v = j.bias - dv;
        P = {j.M[0] * v.x + j.M[1] * v.y, j.M[2] * v.x + j.M[3] * v.y};
        j.P += P;
    } else {
        if (!j.active) return;
        float Cdot = dot(dv, j.axis);
        float lambda;
        if (j.kind == JointKind::Spring) lambda = -j.mass1d * (Cdot + j.bias1d + j.M[0] * j.P1d);
        else lambda = j.mass1d * (-Cdot + j.bias1d);
        float old = j.P1d;
        j.P1d += lambda;
        if (j.kind == JointKind::Rope) j.P1d = std::min(0.f, j.P1d);   // corda só puxa
        lambda = j.P1d - old;
        P = j.axis * lambda;
    }
    b1.vel -= P * b1.invMass;
    b1.angVel -= b1.invI * cross(j.rA, P);
    b2.vel += P * b2.invMass;
    b2.angVel += b2.invI * cross(j.rB, P);
}

void World::substep(float dt) {
    float invDt = dt > 0 ? 1.f / dt : 0;
    broadphase();
    for (Body& b : bodies) {
        if (b.invMass == 0) continue;
        b.vel += (gravity * b.gravityScale + b.force * b.invMass) * dt;
        b.angVel += dt * b.invI * b.torque;
        b.vel = b.vel * (1.f / (1.f + dt * b.linearDamping));
        b.angVel *= 1.f / (1.f + dt * b.angularDamping);
    }
    for (auto& kv : arbiters_) preStep(kv.second, invDt);
    for (Joint& j : joints) if (j.a >= 0) preJoint(j, invDt, dt);
    for (int it = 0; it < iterations; ++it) {
        for (auto& kv : arbiters_) applyImpulse(kv.second);
        for (Joint& j : joints) if (j.a >= 0) applyJoint(j);
    }
    for (Body& b : bodies) {
        if (b.invMass == 0) continue;
        b.pos += b.vel * dt;
        b.angle += b.angVel * dt;
    }
}

void World::step(float dt) {
    if (dt <= 0) return;
    int n = std::max(1, (int)std::ceil(dt * 120.f - 1e-3f));
    n = std::min(n, 8);   // quadro muito longo (app voltando do fundo): no máximo 8 sub-passos
    float h = std::min(dt, 8.f / 120.f) / n;
    for (int i = 0; i < n; ++i) substep(h);
    for (Body& b : bodies) {
        b.force = {};
        b.torque = 0;
    }
}

} // namespace phys
} // namespace mg
