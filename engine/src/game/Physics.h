// Physics.h - física de corpos rígidos 2D (caixas que giram, bolas), no estilo do Box2D-Lite de Erin Catto:
// impulsos sequenciais com acúmulo e "warm starting" (pilhas estáveis), atrito, quique, e juntas (dobradiça, haste,
// corda, mola). Independente do resto da engine: o World só copia posições/velocidades de e para os objetos.
//
// Unidades: pixels do mundo, segundos, y para baixo (como a tela). Ângulos em radianos (positivo = horário na tela).
#pragma once
#include <cstdint>
#include <map>
#include <vector>

#include "../core/Math.h"

namespace mg {
namespace phys {

struct V2 {
    float x = 0, y = 0;
    V2() = default;
    V2(float x_, float y_) : x(x_), y(y_) {}
    V2 operator+(V2 o) const { return {x + o.x, y + o.y}; }
    V2 operator-(V2 o) const { return {x - o.x, y - o.y}; }
    V2 operator*(float s) const { return {x * s, y * s}; }
    V2 operator-() const { return {-x, -y}; }
    V2& operator+=(V2 o) { x += o.x; y += o.y; return *this; }
    V2& operator-=(V2 o) { x -= o.x; y -= o.y; return *this; }
};
inline float dot(V2 a, V2 b) { return a.x * b.x + a.y * b.y; }
inline float cross(V2 a, V2 b) { return a.x * b.y - a.y * b.x; }
inline V2 cross(V2 a, float s) { return {s * a.y, -s * a.x}; }
inline V2 cross(float s, V2 a) { return {-s * a.y, s * a.x}; }
inline float len(V2 a) { return std::sqrt(dot(a, a)); }

enum class Shape { Box, Circle };

struct Body {
    uint64_t key = 0;            // identidade estável entre passos (uid do objeto, ou tile/estático)
    Shape shape = Shape::Box;
    V2 pos, vel;                 // centro
    float angle = 0, angVel = 0;
    V2 half{16, 16};             // meia largura/altura (caixa); raio = half.x (bola)
    float mass = 1, invMass = 1, I = 1, invI = 1;
    float friction = 0.5f, bounce = 0;
    float gravityScale = 1;
    float linearDamping = 0, angularDamping = 0.05f;
    bool fixedRotation = false;
    uint32_t layer = 1, mask = 0xFFFFFFFFu;   // camadas de colisão (só batem se um estiver na máscara do outro)
    bool kinematic = false;      // move por conta própria (herói, plataforma): empurra sem ser empurrado
    V2 force;                    // acumulada no passo (zerada depois)
    float torque = 0;
    bool sleeping = false;
    float sleepTime = 0;
    // Define a massa pela densidade (massa por tile²) e o tamanho; densidade 0 = estático.
    void setMass(float density, float tile);
    bool isStatic() const { return invMass == 0; }
};

struct Contact {
    V2 pos, normal;              // normal de A para B
    float separation = 0;
    float Pn = 0, Pt = 0;        // impulsos acumulados (warm starting)
    float massNormal = 0, massTangent = 0, bias = 0, restitutionBias = 0;
    uint32_t feature = 0;        // identifica o mesmo ponto de contato entre passos
};

enum class JointKind { Hinge, Rod, Rope, Spring };

struct Joint {
    JointKind kind = JointKind::Hinge;
    int a = -1, b = -1;          // índices em bodies; b = -1 = preso no mundo (anchorB em coordenadas do mundo)
    V2 localA, localB;           // âncoras: no corpo (sem giro) ou no mundo
    float length = 0;            // haste/corda/mola: comprimento de descanso
    float stiffness = 30, damping = 1;   // mola: rigidez (1/s²) e amortecimento
    // calculados por passo
    V2 rA, rB, bias, P;
    float M[4] = {0, 0, 0, 0};
    V2 axis;
    float mass1d = 0, bias1d = 0, P1d = 0;
    bool active = true;
};

class World {
public:
    V2 gravity{0, 900};
    int iterations = 10;
    std::vector<Body> bodies;
    std::vector<Joint> joints;

    // Avança dt segundos (em sub-passos fixos de no máximo 1/120 s).
    void step(float dt);
    int contactCount() const;

private:
    struct Arbiter {
        int a = -1, b = -1;
        Contact c[2];
        int n = 0;
        float friction = 0.5f, bounce = 0;
        bool touched = false;
    };
    std::map<std::pair<uint64_t, uint64_t>, Arbiter> arbiters_;
    void substep(float dt);
    void broadphase();
    void preStep(Arbiter& ar, float invDt);
    void applyImpulse(Arbiter& ar);
    void preJoint(Joint& j, float invDt, float dt);
    void applyJoint(Joint& j);
};

// Colisão entre dois corpos: até 2 pontos de contato (normal de a para b). Retorna quantos.
int collide(const Body& a, const Body& b, Contact* out);

} // namespace phys
} // namespace mg
