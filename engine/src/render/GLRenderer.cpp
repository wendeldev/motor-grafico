#include "GLRenderer.h"

#include <GLES2/gl2.h>

#include <algorithm>
#include <cmath>

#include "AssetLoader.h"
#include "Image.h"

namespace mg {

static const char* kVS =
    "attribute vec2 a_pos;\n"
    "attribute vec2 a_uv;\n"
    "attribute vec4 a_color;\n"
    "attribute vec2 a_fx;\n"
    "uniform vec2 u_screen;\n"
    "varying vec2 v_uv;\n"
    "varying vec4 v_color;\n"
    "varying vec2 v_fx;\n"
    "void main() {\n"
    "  v_uv = a_uv;\n"
    "  v_color = a_color;\n"
    "  v_fx = a_fx;\n"
    "  gl_Position = vec4(a_pos.x / u_screen.x * 2.0 - 1.0, 1.0 - a_pos.y / u_screen.y * 2.0, 0.0, 1.0);\n"
    "}\n";

// Efeitos por objeto (v_fx.x = tipo, v_fx.y = intensidade): piscar, tom, cinza, dissolver, holograma, negativo.
static const char* kFS =
    "precision mediump float;\n"
    "uniform sampler2D u_tex;\n"
    "uniform float u_time;\n"
    "varying vec2 v_uv;\n"
    "varying vec4 v_color;\n"
    "varying vec2 v_fx;\n"
    "void main() {\n"
    "  vec4 t = texture2D(u_tex, v_uv);\n"
    "  float k = v_fx.x;\n"
    "  if (k < 0.5) { gl_FragColor = t * v_color; return; }\n"
    "  vec4 c = t * v_color;\n"
    "  if (k < 1.5) c.rgb = mix(c.rgb, vec3(1.0), v_fx.y);\n"
    "  else if (k < 2.5) c = vec4(mix(t.rgb, v_color.rgb, v_fx.y), t.a * v_color.a);\n"
    "  else if (k < 3.5) c.rgb = mix(c.rgb, vec3(dot(c.rgb, vec3(0.299, 0.587, 0.114))), v_fx.y);\n"
    "  else if (k < 4.5) {\n"
    "    float n = fract(sin(dot(floor(gl_FragCoord.xy / 3.0), vec2(12.9898, 78.233))) * 43758.5453);\n"
    "    if (n < v_fx.y) discard;\n"
    "    if (n < v_fx.y + 0.08) c.rgb = vec3(1.0, 0.65, 0.2);\n"
    "  } else if (k < 5.5) {\n"
    "    c.rgb = mix(c.rgb, vec3(0.3, 0.9, 1.0), 0.55 * v_fx.y);\n"
    "    c.a *= 1.0 - v_fx.y * (0.35 + 0.25 * sin(gl_FragCoord.y * 1.4 + u_time * 8.0));\n"
    "  } else c.rgb = mix(c.rgb, 1.0 - c.rgb, v_fx.y);\n"
    "  gl_FragColor = c;\n"
    "}\n";

static const char* kVS3 =
    "attribute vec3 a_pos;\n"
    "attribute vec2 a_uv;\n"
    "attribute vec4 a_color;\n"
    "attribute vec3 a_normal;\n"
    "attribute vec2 a_raw;\n"
    "attribute vec4 a_tangent;\n"
    "attribute float a_ao;\n"
    "uniform mat4 u_mvp;\n"
    "uniform mat4 u_lightMvp;\n"
    "uniform vec3 u_sunDir;\n"
    "uniform float u_shadowPush;\n"
    "varying vec2 v_uv;\n"
    "varying vec2 v_raw;\n"
    "varying vec4 v_color;\n"
    "varying vec3 v_normal;\n"
    "varying vec4 v_tangent;\n"
    "varying vec3 v_world;\n"
    "varying vec4 v_shadow;\n"
    "varying float v_ao;\n"
    "void main() {\n"
    "  v_ao = a_ao;\n"
    "  v_uv = a_uv;\n"
    "  v_raw = a_raw;\n"
    "  v_color = a_color;\n"
    "  v_normal = a_normal;\n"
    "  v_tangent = a_tangent;\n"
    "  v_world = a_pos;\n"
    "  v_shadow = u_lightMvp * vec4(a_pos + u_sunDir * u_shadowPush, 1.0);\n"
    "  gl_Position = u_mvp * vec4(a_pos, 1.0);\n"
    "}\n";

// Luz por pixel: ambiente + sol (com sombra do mapa de sombras, 4 amostras) + até 8 luzes pontuais por lote;
// normal virada para a câmera; neblina linear. Materiais PBR (modelos glTF): metal/rugosidade com GGX,
// Smith e Fresnel de Schlick, mapa de normais (espaço tangente) e emissivo. Sem PBR: difusa simples.
static const char* kFS3 =
    "#ifdef GL_FRAGMENT_PRECISION_HIGH\n"
    "precision highp float;\n"
    "#else\n"
    "precision mediump float;\n"
    "#endif\n"
    "uniform sampler2D u_tex;\n"
    "uniform sampler2D u_shadowMap;\n"
    "uniform sampler2D u_nrmTex;\n"
    "uniform sampler2D u_mrTex;\n"
    "uniform sampler2D u_emTex;\n"
    "uniform vec4 u_nrmRect;\n"
    "uniform vec4 u_mrRect;\n"
    "uniform vec4 u_emRect;\n"
    "uniform sampler2D u_aoTex;\n"
    "uniform vec4 u_aoRect;\n"
    "uniform float u_hasAo;\n"
    "uniform float u_aoStrength;\n"
    "uniform float u_waves;\n"
    "uniform float u_caustics;\n"

    "#if REFRACT\n"
    "uniform sampler2D u_scene;\n"
    "uniform vec2 u_invScreen;\n"
    "uniform float u_refract;\n"
    "#endif\n"
    "uniform float u_blend;\n"
    "uniform float u_time;\n"
    "varying float v_ao;\n"
    "uniform float u_cutout;\n"
    "uniform float u_lit;\n"
    "uniform float u_shadowOn;\n"
    "uniform float u_texel;\n"
    "uniform float u_pbr;\n"
    "uniform float u_metallic;\n"
    "uniform float u_roughness;\n"
    "uniform float u_normalScale;\n"
    "uniform float u_hasNrm;\n"
    "uniform float u_hasMr;\n"
    "uniform float u_hasEm;\n"
    "uniform vec3 u_emissive;\n"
    "uniform vec3 u_sunDir;\n"
    "uniform vec3 u_sunColor;\n"
    "uniform vec3 u_ambient;\n"
    "uniform vec3 u_ambientGround;\n"
    "uniform vec3 u_envTop;\n"
    "uniform vec3 u_envHorizon;\n"
    "uniform vec3 u_eye;\n"
    "uniform vec3 u_lightPos[8];\n"
    "uniform vec3 u_lightColor[8];\n"
    "uniform float u_lightRadius[8];\n"
    "uniform int u_lightCount;\n"
    "uniform float u_lightShadow[8];\n"
    "#if ENV_MAP\n"
    "uniform samplerCube u_env;\n"
    "uniform float u_useEnv;\n"
    "#endif\n"
    "uniform float u_shadowPush;\n"
    "#if POINT_SHADOWS > 0\n"
    "uniform samplerCube u_cube0;\n"
    "#endif\n"
    "#if POINT_SHADOWS > 1\n"
    "uniform samplerCube u_cube1;\n"
    "#endif\n"
    "#if POINT_SHADOWS > 2\n"
    "uniform samplerCube u_cube2;\n"
    "#endif\n"
    "#if POINT_SHADOWS > 3\n"
    "uniform samplerCube u_cube3;\n"
    "#endif\n"
    "uniform vec3 u_fogColor;\n"
    "uniform float u_fogStart;\n"
    "uniform float u_fogEnd;\n"
    "varying vec2 v_uv;\n"
    "varying vec2 v_raw;\n"
    "varying vec4 v_color;\n"
    "varying vec3 v_normal;\n"
    "varying vec4 v_tangent;\n"
    "varying vec3 v_world;\n"
    "varying vec4 v_shadow;\n"
    "float unpackDepth(vec4 c) { return dot(c, vec4(1.0, 1.0 / 255.0, 1.0 / 65025.0, 1.0 / 16581375.0)); }\n"
    "float lit(vec2 uv, float d) { return d - 0.004 > unpackDepth(texture2D(u_shadowMap, uv)) ? 0.0 : 1.0; }\n"
    "vec2 sub(vec4 r) { return r.xy + clamp(v_raw, 0.0, 1.0) * r.zw; }\n"
    // Sombra de luz pontual: distância até a luz (÷ alcance) guardada num cubo; 4 amostras.
    "float cubeLit(samplerCube c, vec3 d, float far) {\n"
    "  float cur = length(d) / far - 0.015;\n"
    "  float o = length(d) * 0.012;\n"
    "  float s = 0.0;\n"
    "  s += cur > unpackDepth(textureCube(c, d + vec3(o, o, 0.0))) ? 0.0 : 1.0;\n"
    "  s += cur > unpackDepth(textureCube(c, d + vec3(-o, 0.0, o))) ? 0.0 : 1.0;\n"
    "  s += cur > unpackDepth(textureCube(c, d + vec3(0.0, -o, -o))) ? 0.0 : 1.0;\n"
    "  s += cur > unpackDepth(textureCube(c, d + vec3(o, -o, o))) ? 0.0 : 1.0;\n"
    "  return s * 0.25;\n"
    "}\n"
    "float pointShadow(float slot, vec3 d, float far) {\n"
    "  if (slot < -0.5) return 1.0;\n"
    "#if POINT_SHADOWS > 0\n"
    "  if (slot < 0.5) return cubeLit(u_cube0, d, far);\n"
    "#endif\n"
    "#if POINT_SHADOWS > 1\n"
    "  if (slot < 1.5) return cubeLit(u_cube1, d, far);\n"
    "#endif\n"
    "#if POINT_SHADOWS > 2\n"
    "  if (slot < 2.5) return cubeLit(u_cube2, d, far);\n"
    "#endif\n"
    "#if POINT_SHADOWS > 3\n"
    "  if (slot < 3.5) return cubeLit(u_cube3, d, far);\n"
    "#endif\n"
    "  return 1.0;\n"
    "}\n"
    // Resposta de uma luz (direção L, cor c já atenuada): difusa (Lambert) ou PBR.
    "vec3 shade(vec3 n, vec3 v, vec3 l, vec3 c, vec3 albedo, float metal, float rough) {\n"
    "  float nl = max(dot(n, l), 0.0);\n"
    "  if (u_pbr < 0.5) return albedo * c * nl;\n"
    "  vec3 h = normalize(v + l);\n"
    "  float nv = max(dot(n, v), 0.001), nh = max(dot(n, h), 0.0), vh = max(dot(v, h), 0.0);\n"
    "  float a = rough * rough, a2 = a * a;\n"
    "  float dd = nh * nh * (a2 - 1.0) + 1.0;\n"
    "  float D = a2 / (3.14159 * dd * dd);\n"
    "  float k = (rough + 1.0) * (rough + 1.0) / 8.0;\n"
    "  float G = nl / (nl * (1.0 - k) + k) * nv / (nv * (1.0 - k) + k);\n"
    "  vec3 F0 = mix(vec3(0.04), albedo, metal);\n"
    "  vec3 F = F0 + (1.0 - F0) * pow(1.0 - vh, 5.0);\n"
    "  vec3 spec = D * G * F / max(4.0 * nl * nv, 0.001);\n"
    "  vec3 kd = (vec3(1.0) - F) * (1.0 - metal);\n"
    // ×π: a mesma escala da difusa simples (cor da luz × albedo × N·L).
    "  return (kd * albedo + spec * 3.14159) * c * nl;\n"
    "}\n"
    "void main() {\n"
    "  vec4 c = texture2D(u_tex, v_uv) * v_color;\n"
    "  if (c.a < u_cutout) discard;\n"
    "  vec3 toEye = u_eye - v_world;\n"
    "  vec3 rgb = c.rgb;\n"    "  float alpha = c.a;\n"
    "  if (u_lit > 0.5) {\n"
    "    vec3 v = normalize(toEye);\n"
    "    vec3 n = normalize(v_normal);\n"
    "    float flip = dot(n, toEye) < 0.0 ? -1.0 : 1.0;\n"
    "    n *= flip;\n"    "    vec3 ng = n;\n"
    "    if (u_hasNrm > 0.5) {\n"
    "      vec3 t = normalize(v_tangent.xyz * flip - n * dot(n, v_tangent.xyz * flip));\n"
    "      vec3 b = cross(n, t) * v_tangent.w;\n"
    "      vec3 tn = texture2D(u_nrmTex, sub(u_nrmRect)).xyz * 2.0 - 1.0;\n"
    "      tn.xy *= u_normalScale;\n"
    "      n = normalize(t * tn.x + b * tn.y + n * tn.z);\n"
    "    }\n"
    // Água: ondulação animada (duas ondas cruzadas perturbam a normal da superfície).
    "    if (u_waves > 0.0) {\n"
    "      vec2 q = v_world.xy * 0.09;\n"
    "      vec2 wv = vec2(sin(q.x * 1.3 + u_time * 1.7) + sin((q.x + q.y) * 0.8 + u_time * 1.1),\n"
    "                     cos(q.y * 1.5 - u_time * 1.4) + cos((q.x - q.y) * 0.9 + u_time * 0.9));\n"
    "      n = normalize(n + vec3(wv * 0.06 * u_waves, 0.0));\n"
    "    }\n"
    "    float metal = u_metallic, rough = u_roughness;\n"
    "    if (u_hasMr > 0.5) {\n"
    "      vec4 mr = texture2D(u_mrTex, sub(u_mrRect));\n"
    "      rough *= mr.g;\n"
    "      metal *= mr.b;\n"
    "    }\n"
    "    rough = clamp(rough, 0.04, 1.0);\n"
    "    float sh = 1.0;\n"
    "    if (u_shadowOn > 0.5) {\n"
    "      vec3 p = v_shadow.xyz / v_shadow.w * 0.5 + 0.5;\n"
    "      if (p.x > 0.0 && p.x < 1.0 && p.y > 0.0 && p.y < 1.0 && p.z < 1.0) {\n"
    "        float t = u_texel;\n"
    "        sh = 0.25 * (lit(p.xy + vec2(-t, -t), p.z) + lit(p.xy + vec2(t, -t), p.z) +\n"
    "                     lit(p.xy + vec2(-t, t), p.z) + lit(p.xy + vec2(t, t), p.z));\n"
    "      }\n"
    "    }\n"
    "    vec3 albedo = c.rgb;\n"    // Oclusão de ambiente: cantos dos blocos (por vértice) e textura do modelo; só na luz indireta.
    "    float ao = v_ao;\n"
    "    if (u_hasAo > 0.5) ao *= mix(1.0, texture2D(u_aoTex, sub(u_aoRect)).r, u_aoStrength);\n"
    // Ambiente: difusa; no PBR, metais refletem o ambiente com a própria cor (menos quanto mais ásperos).
    "    vec3 amb = mix(u_ambientGround, u_ambient, clamp(n.z * 0.5 + 0.5, 0.0, 1.0));\n"    // luz do céu em cima, do chão embaixo
    "    vec3 outc = albedo * amb * ao;\n"
    "    if (u_pbr > 0.5) {\n"
    "      vec3 F0 = mix(vec3(0.04), albedo, metal);\n"
    "      vec3 r = reflect(-v, n);\n"
    "      vec3 env = r.z > 0.0 ? mix(u_envHorizon, u_envTop, r.z) : u_ambient * 0.6 + u_sunColor * 0.4;\n"
    "      env = mix(env, u_ambient, rough * 0.7);\n"
    "#if ENV_MAP\n"
    // Mapa de ambiente: reflexo da cena; quanto mais áspero, mais borrado (nível de mip maior).
    "      if (u_useEnv > 0.5) env = textureCube(u_env, r, rough * 7.0).rgb;\n"
    "#endif\n"
    "      outc = (amb * albedo * (1.0 - metal) + env * F0 * (1.0 - 0.5 * rough)) * ao;\n"    // Vidro/água: nos ângulos rasantes reflete mais e fica menos transparente (Fresnel).
    "      if (u_blend > 0.5) {\n"
    "        float fr = pow(1.0 - max(dot(n, v), 0.0), 5.0);\n"
    "        alpha = clamp(alpha + (1.0 - alpha) * mix(0.04, 1.0, fr) * (1.0 - rough), 0.0, 1.0);\n"    "        outc = mix(outc, env * ao, fr * (1.0 - rough));\n"
    "      }\n"
    "    }\n"
    "    outc += shade(n, v, u_sunDir, u_sunColor * sh, albedo, metal, rough);\n"    // Cáusticas: a luz do sol focada pelas ondas forma linhas claras que dançam no fundo da água.
    "    if (u_caustics > 0.0) {\n"
    "      vec2 cq = v_world.xy * 0.045;\n"
    "      vec2 wq = cq + 0.45 * vec2(sin(cq.y * 2.3 + u_time * 1.4), cos(cq.x * 2.1 - u_time * 1.2));\n"
    "      float c1 = abs(sin(wq.x * 3.1 + u_time * 0.9) + sin(wq.y * 2.7 - u_time * 1.1));\n"
    "      float c2 = abs(sin((wq.x + wq.y) * 2.2 - u_time * 1.3) + sin((wq.x - wq.y) * 2.6 + u_time * 0.7));\n"
    "      float cau = pow(max(0.0, 1.0 - min(c1, c2) * 0.9), 5.0);\n"
    "      outc += albedo * u_sunColor * sh * cau * 1.6 * u_caustics * max(dot(n, u_sunDir), 0.2);\n"
    "    }\n"
    "    for (int i = 0; i < 8; i++) {\n"
    "      if (i >= u_lightCount) break;\n"
    "      vec3 d = u_lightPos[i] - v_world;\n"
    "      float dist = length(d);\n"
    "      float att = clamp(1.0 - dist / u_lightRadius[i], 0.0, 1.0);\n"
    "      vec3 l = d / max(dist, 0.001);\n"
    // Luz pontual: um pouco de luz mesmo em faces de lado (como uma tocha iluminando o ambiente).
    "      vec3 lc = u_lightColor[i] * att * att;\n"
    "      float sl = u_lightShadow[i];\n"
    "      if (sl > -0.5 && att > 0.0) {\n"
    // Consulta um pouco à frente da superfície (normal) e, nos sprites, deslocada para a luz.
    "        vec3 pw = v_world + ng * 1.5 + l * u_shadowPush;\n"
    "        lc *= pointShadow(sl, pw - u_lightPos[i], u_lightRadius[i]);\n"
    "      }\n"
    "      outc += 0.65 * shade(n, v, l, lc, albedo, metal, rough) + 0.35 * albedo * lc * (1.0 - metal) * ao;\n"
    "    }\n"
    "    rgb = outc;\n"
    "    vec3 em = u_emissive;\n"
    "    if (u_hasEm > 0.5) em *= texture2D(u_emTex, sub(u_emRect)).rgb;\n"
    "    rgb += em;\n"    "#if REFRACT\n"
    // Refração: o que está atrás (cópia da cena opaca) aparece deslocado pela inclinação da superfície
    // (ondas, mapa de normais) e tingido pela cor do material; a superfície entra por cima com a sua opacidade.
    "    if (u_refract > 0.0) {\n"
    "      vec2 suv = gl_FragCoord.xy * u_invScreen + (n.xy - ng.xy) * 0.05 * u_refract;\n"
    "      vec3 behind = texture2D(u_scene, clamp(suv, vec2(0.001), vec2(0.999))).rgb * mix(vec3(1.0), albedo, 0.35);\n"
    "      rgb = mix(behind, rgb, alpha);\n"
    "      alpha = 1.0;\n"
    "    }\n"
    "#endif\n"
    "  }\n"
    "  if (u_fogEnd > u_fogStart) {\n"
    "    float f = clamp((length(toEye) - u_fogStart) / (u_fogEnd - u_fogStart), 0.0, 1.0);\n"
    "    rgb = mix(rgb, u_fogColor, f);\n"
    "  }\n"
    "  gl_FragColor = vec4(rgb, alpha);\n"
    "}\n";

// Sombra das luzes pontuais: distância até a luz (÷ alcance) em RGBA, numa face do cubo por vez.
static const char* kVSCube =
    "attribute vec3 a_pos;\n"
    "attribute vec2 a_uv;\n"
    "uniform mat4 u_mvp;\n"
    "varying vec2 v_uv;\n"
    "varying vec3 v_world;\n"
    "void main() { v_uv = a_uv; v_world = a_pos; gl_Position = u_mvp * vec4(a_pos, 1.0); }\n";
static const char* kFSCube =
    "#ifdef GL_FRAGMENT_PRECISION_HIGH\n"
    "precision highp float;\n"
    "#else\n"
    "precision mediump float;\n"
    "#endif\n"
    "uniform sampler2D u_tex;\n"
    "uniform vec3 u_lightPos;\n"
    "uniform float u_far;\n"
    "varying vec2 v_uv;\n"
    "varying vec3 v_world;\n"
    "vec4 packDepth(float d) {\n"
    "  vec4 e = fract(vec4(1.0, 255.0, 65025.0, 16581375.0) * d);\n"
    "  return e - e.yzww * vec4(1.0 / 255.0, 1.0 / 255.0, 1.0 / 255.0, 0.0);\n"
    "}\n"
    "void main() {\n"
    "  if (texture2D(u_tex, v_uv).a < 0.5) discard;\n"
    "  gl_FragColor = packDepth(clamp(length(v_world - u_lightPos) / u_far, 0.0, 0.9999));\n"
    "}\n";

// Passada de sombra: profundidade vista do sol, guardada em RGBA (funciona em qualquer GLES2).
static const char* kVSShadow =
    "attribute vec3 a_pos;\n"
    "attribute vec2 a_uv;\n"
    "uniform mat4 u_lightMvp;\n"
    "varying vec2 v_uv;\n"
    "void main() { v_uv = a_uv; gl_Position = u_lightMvp * vec4(a_pos, 1.0); }\n";
static const char* kFSShadow =
    "#ifdef GL_FRAGMENT_PRECISION_HIGH\n"
    "precision highp float;\n"
    "#else\n"
    "precision mediump float;\n"
    "#endif\n"
    "uniform sampler2D u_tex;\n"
    "varying vec2 v_uv;\n"
    "vec4 packDepth(float d) {\n"
    "  vec4 e = fract(vec4(1.0, 255.0, 65025.0, 16581375.0) * d);\n"
    "  return e - e.yzww * vec4(1.0 / 255.0, 1.0 / 255.0, 1.0 / 255.0, 0.0);\n"
    "}\n"
    "void main() {\n"
    "  if (texture2D(u_tex, v_uv).a < 0.5) discard;\n"
    "  gl_FragColor = packDepth(gl_FragCoord.z);\n"
    "}\n";

static GLuint compile(GLenum type, const char* src, std::string& err) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetShaderInfoLog(s, sizeof log, nullptr, log);
        err = log;
        glDeleteShader(s);
        return 0;
    }
    return s;
}

static GLuint uploadTexture(int w, int h, const unsigned char* rgba) {
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    return t;
}

bool GLRenderer::init(std::string& err) {
    // Contexto novo: os ids antigos não são válidos, apenas esquecemos.
    post_.reset();
    entries_.clear();
    pages_.clear();
    standalone_.clear();
    program_ = 0;
    program3d_ = 0;
    programShadow_ = 0;
    programCube_ = 0;
    shadowFbo_ = shadowTex_ = shadowDepth_ = 0;
    cubeFbo_ = cubeDepth_ = casterVbo_ = 0;
    envTex_ = envFbo_ = envDepth_ = 0;
    sceneTex_ = 0;
    sceneW_ = sceneH_ = 0;
    envOk_ = true;
    envReady_ = 0;
    envFace_ = 0;
    for (auto& c : cubeTex_) c = 0;
    cubeOk_ = true;
    GLuint vs = compile(GL_VERTEX_SHADER, kVS, err);
    if (!vs) return false;
    GLuint fs = compile(GL_FRAGMENT_SHADER, kFS, err);
    if (!fs) return false;
    GLuint p = glCreateProgram();
    glAttachShader(p, vs);
    glAttachShader(p, fs);
    glLinkProgram(p);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetProgramInfoLog(p, sizeof log, nullptr, log);
        err = log;
        return false;
    }
    program_ = p;
    aPos_ = glGetAttribLocation(p, "a_pos");
    aUv_ = glGetAttribLocation(p, "a_uv");
    aColor_ = glGetAttribLocation(p, "a_color");
    aFx_ = glGetAttribLocation(p, "a_fx");
    uTime_ = glGetUniformLocation(p, "u_time");
    uScreen_ = glGetUniformLocation(p, "u_screen");
    uTex_ = glGetUniformLocation(p, "u_tex");
    // Programas do modo 3D: cena (luz, sombra, neblina) e passada de sombra.
    {
        auto link = [&](const char* vsrc, const char* fsrc, GLuint& out) -> bool {
            std::string e3;
            GLuint v3 = compile(GL_VERTEX_SHADER, vsrc, e3), f3 = v3 ? compile(GL_FRAGMENT_SHADER, fsrc, e3) : 0;
            if (!v3 || !f3) { err = "shader 3D: " + e3; return false; }
            GLuint p3 = glCreateProgram();
            glAttachShader(p3, v3);
            glAttachShader(p3, f3);
            glBindAttribLocation(p3, 0, "a_pos");
            glBindAttribLocation(p3, 1, "a_uv");
            glBindAttribLocation(p3, 2, "a_color");
            glBindAttribLocation(p3, 3, "a_normal");
            glBindAttribLocation(p3, 4, "a_raw");
            glBindAttribLocation(p3, 5, "a_tangent");
            glBindAttribLocation(p3, 6, "a_ao");
            glLinkProgram(p3);
            glDeleteShader(v3);
            glDeleteShader(f3);
            GLint ok3 = 0;
            glGetProgramiv(p3, GL_LINK_STATUS, &ok3);
            if (!ok3) {
                char log[1024];
                glGetProgramInfoLog(p3, sizeof log, nullptr, log);
                err = std::string("shader 3D não ligou: ") + log;
                return false;
            }
            out = p3;
            return true;
        };
        // Sombras de luzes pontuais: um cubo por luz, nas unidades de textura 5.. (0-4 já usadas).
        GLint units = 8;
        glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &units);
        // Unidades: 0 cor, 1 sombra do sol, 2-4 normais/metal/emissivo, 5 oclusão, 6 ambiente, 7 cópia da cena
        // (refração), 8.. sombras das luzes.
        envSlot_ = units >= 7;
        refractSlot_ = units >= 8;
        cubeSlots_ = std::max(0, std::min(4, (int)units - 8));
        std::string fs3 = "#define POINT_SHADOWS " + std::to_string(cubeSlots_) + "\n#define ENV_MAP " +
                          std::to_string(envSlot_ ? 1 : 0) + "\n#define REFRACT " + std::to_string(refractSlot_ ? 1 : 0) +
                          "\n" + kFS3;
        if (!link(kVS3, fs3.c_str(), program3d_) || !link(kVSShadow, kFSShadow, programShadow_)) return false;
        if (!link(kVSCube, kFSCube, programCube_)) { programCube_ = 0; cubeSlots_ = 0; err.clear(); }
    }
    glGenBuffers(1, &vbo_);
    const unsigned char white[4] = {255, 255, 255, 255};
    white_ = uploadTexture(1, 1, white);
    GLint mx = 2048;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &mx);
    maxTex_ = std::max(256, std::min(2048, (int)mx));
    return true;
}

void GLRenderer::releaseTextures() {
    for (auto& p : pages_) glDeleteTextures(1, &p.tex);
    for (auto t : standalone_) glDeleteTextures(1, &t);
    pages_.clear();
    standalone_.clear();
    entries_.clear();
}

const GLRenderer::Entry& GLRenderer::entryFor(const std::string& path) {
    auto it = entries_.find(path);
    if (it != entries_.end()) return it->second;
    Image img;
    // Já decodificada em segundo plano (AssetLoader)? Só falta enviar para a GPU.
    if (!AssetLoader::get().takeImage(path, img)) loadImage(path, img);
    const int pad = 2;
    int w = img.w + 2 * pad, h = img.h + 2 * pad;
    Entry e;
    if (w > maxTex_ || h > maxTex_) {
        // Grande demais para o atlas: textura própria.
        e.tex = uploadTexture(img.w, img.h, img.rgba.data());
        standalone_.push_back(e.tex);
        return entries_[path] = e;
    }
    // Procura espaço numa página (prateleiras da esquerda para a direita, de cima para baixo).
    Page* page = nullptr;
    for (auto& p : pages_) {
        if (p.x + w > p.size) { p.x = 0; p.y += p.shelfH; p.shelfH = 0; }
        if (p.y + h <= p.size) { page = &p; break; }
    }
    if (!page) {
        Page np;
        np.size = maxTex_;
        std::vector<unsigned char> clear((size_t)np.size * np.size * 4, 0);
        np.tex = uploadTexture(np.size, np.size, clear.data());
        pages_.push_back(np);
        page = &pages_.back();
    }
    // Copia a imagem com a borda repetida (extrude) de 2 px.
    std::vector<unsigned char> buf((size_t)w * h * 4);
    for (int y = 0; y < h; ++y) {
        int sy = std::min(img.h - 1, std::max(0, y - pad));
        for (int x = 0; x < w; ++x) {
            int sx = std::min(img.w - 1, std::max(0, x - pad));
            std::copy_n(&img.rgba[((size_t)sy * img.w + sx) * 4], 4, &buf[((size_t)y * w + x) * 4]);
        }
    }
    glBindTexture(GL_TEXTURE_2D, page->tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, page->x, page->y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, buf.data());
    float inv = 1.f / page->size;
    e.tex = page->tex;
    e.u0 = (page->x + pad) * inv;
    e.v0 = (page->y + pad) * inv;
    e.u1 = (page->x + pad + img.w) * inv;
    e.v1 = (page->y + pad + img.h) * inv;
    page->x += w;
    page->shelfH = std::max(page->shelfH, h);
    return entries_[path] = e;
}

void GLRenderer::render(const DrawList& list, int w, int h) {
    bool pp = post_.begin(list.post, &list.lighting, w, h);
    renderList(list, w, h);
    if (pp) post_.end(list.post, &list.lighting, w, h);
}

void GLRenderer::render3D(const DrawList3D& list, int w, int h) {
    bool pp = post_.begin(list.post, nullptr, w, h);
    renderList3D(list, w, h);
    if (pp) post_.end(list.post, nullptr, w, h);
}

void GLRenderer::renderList(const DrawList& list, int w, int h) {
    drawCalls_ = 0;
    quads_ = (int)list.quads.size();
    glViewport(0, 0, w, h);
    glClearColor(list.clear.r, list.clear.g, list.clear.b, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    if (!program_ || list.quads.empty()) return;
    glUseProgram(program_);
    glUniform2f(uScreen_, (float)w, (float)h);
    glUniform1i(uTex_, 0);
    glActiveTexture(GL_TEXTURE0);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    const GLsizei stride = 10 * sizeof(float);
    glEnableVertexAttribArray((GLuint)aPos_);
    glEnableVertexAttribArray((GLuint)aUv_);
    glEnableVertexAttribArray((GLuint)aColor_);
    if (aFx_ >= 0) glEnableVertexAttribArray((GLuint)aFx_);
    glUniform1f(uTime_, list.post.time);

    // Resolve a textura (página do atlas) de cada imagem usada neste quadro.
    std::vector<const Entry*> ents(list.textures.size());
    for (size_t t = 0; t < list.textures.size(); ++t) ents[t] = &entryFor(list.textures[t]);
    Entry whiteEntry;
    whiteEntry.tex = white_;
    size_t i = 0;
    const size_t n = list.quads.size();
    while (i < n) {
        const Entry* e0 = list.quads[i].tex >= 0 ? ents[(size_t)list.quads[i].tex] : &whiteEntry;
        GLuint tex = e0->tex;
        bool additive = list.quads[i].additive;
        verts_.clear();
        size_t j = i;
        // Agrupa quads consecutivos da mesma textura/página e do mesmo modo de mistura (ordem preservada).
        while (j < n && (j - i) < 8000) {
            const Quad& q = list.quads[j];
            const Entry* e = q.tex >= 0 ? ents[(size_t)q.tex] : &whiteEntry;
            if (e->tex != tex || q.additive != additive) break;
            float du = e->u1 - e->u0, dv = e->v1 - e->v0;
            float u0 = e->u0 + q.u0 * du, u1 = e->u0 + q.u1 * du;
            float v0 = e->v0 + q.v0 * dv, v1 = e->v0 + q.v1 * dv;
            float v[6][4] = {{q.x0, q.y0, u0, v0}, {q.x1, q.y0, u1, v0}, {q.x1, q.y1, u1, v1},
                             {q.x0, q.y0, u0, v0}, {q.x1, q.y1, u1, v1}, {q.x0, q.y1, u0, v1}};
            if (q.rot != 0) {   // girado em volta do centro
                float cx = (q.x0 + q.x1) * 0.5f, cy = (q.y0 + q.y1) * 0.5f, c = std::cos(q.rot), s = std::sin(q.rot);
                for (auto& p : v) {
                    float dx = p[0] - cx, dy = p[1] - cy;
                    p[0] = cx + dx * c - dy * s;
                    p[1] = cy + dx * s + dy * c;
                }
            }
            for (auto& p : v) {
                verts_.insert(verts_.end(), {p[0], p[1], p[2], p[3], q.color.r, q.color.g, q.color.b, q.color.a, (float)q.fx, q.fxAmount});
            }
            ++j;
        }
        glBindTexture(GL_TEXTURE_2D, tex);
        glBlendFunc(GL_SRC_ALPHA, additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(verts_.size() * sizeof(float)), verts_.data(), GL_STREAM_DRAW);
        glVertexAttribPointer((GLuint)aPos_, 2, GL_FLOAT, GL_FALSE, stride, (const void*)0);
        glVertexAttribPointer((GLuint)aUv_, 2, GL_FLOAT, GL_FALSE, stride, (const void*)(2 * sizeof(float)));
        glVertexAttribPointer((GLuint)aColor_, 4, GL_FLOAT, GL_FALSE, stride, (const void*)(4 * sizeof(float)));
        if (aFx_ >= 0) glVertexAttribPointer((GLuint)aFx_, 2, GL_FLOAT, GL_FALSE, stride, (const void*)(8 * sizeof(float)));
        glDrawArrays(GL_TRIANGLES, 0, (GLsizei)(verts_.size() / 10));
        ++drawCalls_;
        i = j;
    }
    glDisableVertexAttribArray((GLuint)aPos_);
    glDisableVertexAttribArray((GLuint)aUv_);
    glDisableVertexAttribArray((GLuint)aColor_);
    if (aFx_ >= 0) glDisableVertexAttribArray((GLuint)aFx_);
}

void GLRenderer::setQuality(int q) { quality_ = q < 0 ? 0 : q > 2 ? 2 : q; }

void GLRenderer::ensureShadowTarget() {
    // Tamanho pela qualidade: alta 2048², média (e baixa, se alguém pedir sombra) 1024².
    GLint mx = 2048;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &mx);
    int want = std::min(quality_ >= 2 ? 2048 : 1024, (int)mx);
    if (shadowFbo_ && shadowSize_ == want) return;
    if (shadowFbo_) {   // mudou a qualidade: refaz com o tamanho novo
        glDeleteFramebuffers(1, &shadowFbo_);
        glDeleteRenderbuffers(1, &shadowDepth_);
        glDeleteTextures(1, &shadowTex_);
        shadowFbo_ = shadowDepth_ = shadowTex_ = 0;
    }
    shadowSize_ = want;
    glGenTextures(1, &shadowTex_);
    glBindTexture(GL_TEXTURE_2D, shadowTex_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, shadowSize_, shadowSize_, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glGenRenderbuffers(1, &shadowDepth_);
    glBindRenderbuffer(GL_RENDERBUFFER, shadowDepth_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, shadowSize_, shadowSize_);
    glGenFramebuffers(1, &shadowFbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, shadowTex_, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, shadowDepth_);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) shadowOk_ = false;
}

bool GLRenderer::ensureEnv() {
    if (!envOk_) return false;
    if (envTex_) return true;
    glGenTextures(1, &envTex_);
    glBindTexture(GL_TEXTURE_CUBE_MAP, envTex_);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    for (int f = 0; f < 6; ++f)
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + (GLenum)f, 0, GL_RGBA, envSize_, envSize_, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
    glGenRenderbuffers(1, &envDepth_);
    glBindRenderbuffer(GL_RENDERBUFFER, envDepth_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, envSize_, envSize_);
    glGenFramebuffers(1, &envFbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, envFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X, envTex_, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, envDepth_);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) envOk_ = false;   // segue com o céu simples
    return envOk_;
}

bool GLRenderer::ensureCube(int k) {
    if (!cubeOk_) return false;
    int want = quality_ >= 2 ? 256 : 128;
    if (want != cubeSize_) {   // mudou a qualidade: refaz os cubos
        if (cubeFbo_) glDeleteFramebuffers(1, &cubeFbo_);
        if (cubeDepth_) glDeleteRenderbuffers(1, &cubeDepth_);
        for (auto& c : cubeTex_) if (c) glDeleteTextures(1, &c), c = 0;
        cubeFbo_ = cubeDepth_ = 0;
        cubeSize_ = want;
    }
    if (!cubeFbo_) {
        glGenFramebuffers(1, &cubeFbo_);
        glGenRenderbuffers(1, &cubeDepth_);
        glBindRenderbuffer(GL_RENDERBUFFER, cubeDepth_);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, cubeSize_, cubeSize_);
        glBindFramebuffer(GL_FRAMEBUFFER, cubeFbo_);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, cubeDepth_);
    }
    if (!cubeTex_[k]) {
        glGenTextures(1, &cubeTex_[k]);
        glBindTexture(GL_TEXTURE_CUBE_MAP, cubeTex_[k]);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        for (int f = 0; f < 6; ++f)
            glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + (GLenum)f, 0, GL_RGBA, cubeSize_, cubeSize_, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glBindFramebuffer(GL_FRAMEBUFFER, cubeFbo_);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X, cubeTex_[k], 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            cubeOk_ = false;   // aparelho não desenha em cubo: segue sem sombras de luzes pontuais
            return false;
        }
    }
    return true;
}

void GLRenderer::uploadBatch(const Batch3D& b, const Entry* e) {
    float du = e->u1 - e->u0, dv = e->v1 - e->v0;
    verts_.clear();
    verts_.reserve(b.verts.size() * 19);
    for (const Vertex3D& v : b.verts)
        verts_.insert(verts_.end(), {v.x, v.y, v.z, e->u0 + v.u * du, e->v0 + v.v * dv, v.r, v.g, v.b, v.a, v.nx, v.ny, v.nz,
                                     v.u, v.v, v.tx, v.ty, v.tz, v.tw, v.ao});
    const GLsizei stride = 19 * sizeof(float);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(verts_.size() * sizeof(float)), verts_.data(), GL_STREAM_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (const void*)0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride, (const void*)(3 * sizeof(float)));
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, (const void*)(5 * sizeof(float)));
    glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, stride, (const void*)(9 * sizeof(float)));
    glVertexAttribPointer(4, 2, GL_FLOAT, GL_FALSE, stride, (const void*)(12 * sizeof(float)));
    glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, stride, (const void*)(14 * sizeof(float)));
    glVertexAttribPointer(6, 1, GL_FLOAT, GL_FALSE, stride, (const void*)(18 * sizeof(float)));
}

void GLRenderer::renderList3D(const DrawList3D& list, int w, int h) {
    drawCalls_ = 0;
    quads_ = (int)list.triangles() / 2;
    if (!program3d_) return;
    const Lighting3D& L = list.lighting;
    GLint prevFbo = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
    std::vector<const Entry*> ents(list.textures.size());
    for (size_t t = 0; t < list.textures.size(); ++t) ents[t] = &entryFor(list.textures[t]);
    Entry whiteEntry;
    whiteEntry.tex = white_;
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    for (GLuint a = 0; a < 7; ++a) glEnableVertexAttribArray(a);

    // Quem projeta sombra (blocos, modelos, silhuetas de sprites): enviado uma vez para a GPU e
    // reaproveitado pela passada do sol e pelas 6 faces de cada luz pontual com sombra.
    bool shadows = L.shadows && shadowOk_;
    if (shadows) {
        ensureShadowTarget();
        shadows = shadowOk_;
    }
    int cubes = programCube_ && cubeOk_ ? std::min(cubeSlots_, (int)L.shadowLights.size()) : 0;
    struct Range { GLint first; GLsizei count; GLuint tex; Vec3 lo, hi; };
    std::vector<Range> ranges;
    // Todos os lotes vão para a GPU de uma vez só, num buffer do quadro (antes: um envio por lote e por passada —
    // centenas de envios por quadro, caros no celular). Cada lote desenha o seu pedaço (first, count).
    std::vector<GLint> first(list.batches.size(), -1);
    casterVerts_.clear();
    {
        size_t total = 0;
        for (const Batch3D& b : list.batches) total += b.verts.size();
        casterVerts_.reserve(total * 19);
    }
    for (size_t bi = 0; bi < list.batches.size(); ++bi) {
        const Batch3D& b = list.batches[bi];
        if (b.verts.empty()) continue;
        const Entry* e = b.tex >= 0 ? ents[(size_t)b.tex] : &whiteEntry;
        first[bi] = (GLint)(casterVerts_.size() / 19);
        bool caster = !b.translucent && b.caster;   // inclui as silhuetas (shadowOnly)
        Range r{first[bi], (GLsizei)b.verts.size(), e->tex, Vec3(1e30f, 1e30f, 1e30f), Vec3(-1e30f, -1e30f, -1e30f)};
        float du = e->u1 - e->u0, dv = e->v1 - e->v0;
        for (const Vertex3D& v : b.verts) {
            casterVerts_.insert(casterVerts_.end(), {v.x, v.y, v.z, e->u0 + v.u * du, e->v0 + v.v * dv, v.r, v.g, v.b, v.a,
                                                     v.nx, v.ny, v.nz, v.u, v.v, v.tx, v.ty, v.tz, v.tw, v.ao});
            if (caster) {
                r.lo = Vec3(std::min(r.lo.x, v.x), std::min(r.lo.y, v.y), std::min(r.lo.z, v.z));
                r.hi = Vec3(std::max(r.hi.x, v.x), std::max(r.hi.y, v.y), std::max(r.hi.z, v.z));
            }
        }
        if (caster) ranges.push_back(r);
    }
    if (!casterVbo_) glGenBuffers(1, &casterVbo_);
    glBindBuffer(GL_ARRAY_BUFFER, casterVbo_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(casterVerts_.size() * sizeof(float)), casterVerts_.data(), GL_STREAM_DRAW);
    // Liga o buffer do quadro: completo (cena) ou só posição e UV (mapas de sombra).
    auto bindFrame = [&](bool full) {
        const GLsizei stride = 19 * sizeof(float);
        glBindBuffer(GL_ARRAY_BUFFER, casterVbo_);
        glEnableVertexAttribArray(0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (const void*)0);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride, (const void*)(3 * sizeof(float)));
        if (!full) {
            for (GLuint a = 2; a < 7; ++a) glDisableVertexAttribArray(a);
            return;
        }
        for (GLuint a = 2; a < 7; ++a) glEnableVertexAttribArray(a);
        glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, (const void*)(5 * sizeof(float)));
        glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, stride, (const void*)(9 * sizeof(float)));
        glVertexAttribPointer(4, 2, GL_FLOAT, GL_FALSE, stride, (const void*)(12 * sizeof(float)));
        glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, stride, (const void*)(14 * sizeof(float)));
        glVertexAttribPointer(6, 1, GL_FLOAT, GL_FALSE, stride, (const void*)(18 * sizeof(float)));
    };
    if (shadows || cubes > 0) bindFrame(false);
    auto beginDepthPass = [&](GLuint fbo, int size) {
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glViewport(0, 0, size, size);
        glClearColor(1, 1, 1, 1);
        glClearDepthf(1.f);
        glDepthMask(GL_TRUE);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        glDisable(GL_BLEND);
        glActiveTexture(GL_TEXTURE0);
    };

    // 1) Mapa de sombras do sol.
    if (shadows) {
        beginDepthPass(shadowFbo_, shadowSize_);
        glUseProgram(programShadow_);
        glUniformMatrix4fv(glGetUniformLocation(programShadow_, "u_lightMvp"), 1, GL_FALSE, L.lightViewProj.m);
        glUniform1i(glGetUniformLocation(programShadow_, "u_tex"), 0);
        for (const Range& r : ranges) {
            glBindTexture(GL_TEXTURE_2D, r.tex);
            glDrawArrays(GL_TRIANGLES, r.first, r.count);
            ++drawCalls_;
        }
    }

    // 1b) Sombras das luzes pontuais: 6 faces (90°) por luz; só o que está no alcance da luz.
    std::vector<int> cubeOfLight(L.lights.size(), -1);
    for (int k = 0; k < cubes; ++k) {
        int li = L.shadowLights[(size_t)k];
        if (li < 0 || li >= (int)L.lights.size() || !ensureCube(k)) continue;
        const PointLight3D& pl = L.lights[(size_t)li];
        cubeOfLight[(size_t)li] = k;
        glUseProgram(programCube_);
        glUniform1i(glGetUniformLocation(programCube_, "u_tex"), 0);
        glUniform3f(glGetUniformLocation(programCube_, "u_lightPos"), pl.pos.x, pl.pos.y, pl.pos.z);
        glUniform1f(glGetUniformLocation(programCube_, "u_far"), pl.radius);
        GLint uMvp = glGetUniformLocation(programCube_, "u_mvp");
        static const Vec3 dirs[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
        static const Vec3 ups[6] = {{0, -1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}, {0, -1, 0}, {0, -1, 0}};
        Mat4 proj = Mat4::perspective(3.14159265f * 0.5f, 1.f, 1.f, std::max(2.f, pl.radius));
        for (int f = 0; f < 6; ++f) {
            glBindFramebuffer(GL_FRAMEBUFFER, cubeFbo_);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + (GLenum)f, cubeTex_[k], 0);
            beginDepthPass(cubeFbo_, cubeSize_);
            Mat4 vp = proj * Mat4::lookAt(pl.pos, pl.pos + dirs[f], ups[f]);
            glUniformMatrix4fv(uMvp, 1, GL_FALSE, vp.m);
            for (const Range& r : ranges) {
                Vec3 q(clampf(pl.pos.x, r.lo.x, r.hi.x), clampf(pl.pos.y, r.lo.y, r.hi.y), clampf(pl.pos.z, r.lo.z, r.hi.z));
                if ((q - pl.pos).length() >= pl.radius) continue;
                glBindTexture(GL_TEXTURE_2D, r.tex);
                glDrawArrays(GL_TRIANGLES, r.first, r.count);
                ++drawCalls_;
            }
        }
    }
    if (shadows || cubes > 0) glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFbo);

    // 2) Configuração do programa da cena (vale para o mapa de ambiente e para a tela).
    bindFrame(true);
    glUseProgram(program3d_);
    glUniformMatrix4fv(glGetUniformLocation(program3d_, "u_mvp"), 1, GL_FALSE, list.viewProj.m);
    glUniformMatrix4fv(glGetUniformLocation(program3d_, "u_lightMvp"), 1, GL_FALSE, L.lightViewProj.m);
    glUniform1i(glGetUniformLocation(program3d_, "u_tex"), 0);
    glUniform1i(glGetUniformLocation(program3d_, "u_shadowMap"), 1);
    glUniform1f(glGetUniformLocation(program3d_, "u_shadowOn"), shadows ? 1.f : 0.f);
    glUniform1f(glGetUniformLocation(program3d_, "u_texel"), shadowSize_ > 0 ? 0.75f / shadowSize_ : 0.f);
    glUniform3f(glGetUniformLocation(program3d_, "u_sunDir"), L.sunDir.x, L.sunDir.y, L.sunDir.z);
    glUniform3f(glGetUniformLocation(program3d_, "u_sunColor"), L.sun.r, L.sun.g, L.sun.b);
    glUniform3f(glGetUniformLocation(program3d_, "u_ambient"), L.ambient.r, L.ambient.g, L.ambient.b);
    {
        const Color& g = L.ambientGround.r < 0 ? L.ambient : L.ambientGround;
        glUniform3f(glGetUniformLocation(program3d_, "u_ambientGround"), g.r, g.g, g.b);
    }
    glUniform3f(glGetUniformLocation(program3d_, "u_eye"), L.eye.x, L.eye.y, L.eye.z);
    // Reflexo dos metais: o céu (ou, sem céu, a luz ambiente um pouco mais forte).
    {
        Color top = L.sky ? L.skyTop : Color(L.ambient.r * 1.3f, L.ambient.g * 1.3f, L.ambient.b * 1.3f, 1);
        Color hor = L.sky ? L.skyHorizon : top;
        glUniform3f(glGetUniformLocation(program3d_, "u_envTop"), top.r, top.g, top.b);
        glUniform3f(glGetUniformLocation(program3d_, "u_envHorizon"), hor.r, hor.g, hor.b);
    }
    // Luzes pontuais: cada lote manda as suas (até 8); só reenvia quando a lista muda.
    GLint uLP = glGetUniformLocation(program3d_, "u_lightPos"), uLC = glGetUniformLocation(program3d_, "u_lightColor"),
          uLR = glGetUniformLocation(program3d_, "u_lightRadius"), uLN = glGetUniformLocation(program3d_, "u_lightCount"),
          uLS = glGetUniformLocation(program3d_, "u_lightShadow");
    // Cubos de sombra nas unidades 6.. (a 5 é o mapa de ambiente).
    for (int k = 0; k < cubeSlots_; ++k) {
        std::string nm = "u_cube" + std::to_string(k);
        glUniform1i(glGetUniformLocation(program3d_, nm.c_str()), 8 + k);
        glActiveTexture(GL_TEXTURE8 + (GLenum)k);
        glBindTexture(GL_TEXTURE_CUBE_MAP, cubeTex_[k]);
    }
    glActiveTexture(GL_TEXTURE0);
    std::vector<int> sentLights;
    bool lightsSent = false;
    auto sendLights = [&](const Batch3D& b) {
        std::vector<int> want;
        if (b.lightsAssigned) want = b.lights;
        else for (int i = 0; i < (int)std::min<size_t>(8, L.lights.size()); ++i) want.push_back(i);
        if (lightsSent && want == sentLights) return;
        float lp[24] = {0}, lc[24] = {0}, lr[8] = {1, 1, 1, 1, 1, 1, 1, 1};
        int n = 0;
        for (int idx : want) {
            if (n >= 8 || idx < 0 || idx >= (int)L.lights.size()) continue;
            const PointLight3D& p = L.lights[(size_t)idx];
            lp[n * 3] = p.pos.x; lp[n * 3 + 1] = p.pos.y; lp[n * 3 + 2] = p.pos.z;
            lc[n * 3] = p.color.r; lc[n * 3 + 1] = p.color.g; lc[n * 3 + 2] = p.color.b;
            lr[n] = p.radius;
            ++n;
        }
        glUniform3fv(uLP, 8, lp);
        glUniform3fv(uLC, 8, lc);
        glUniform1fv(uLR, 8, lr);
        glUniform1i(uLN, n);
        float ls[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
        n = 0;
        for (int idx : want) {
            if (n >= 8 || idx < 0 || idx >= (int)L.lights.size()) continue;
            ls[n++] = (float)cubeOfLight[(size_t)idx];
        }
        glUniform1fv(uLS, 8, ls);
        sentLights = want;
        lightsSent = true;
    };
    // Material do lote (PBR) e texturas extras nas unidades 2 (normais), 3 (metal/rugosidade) e 4 (emissivo).
    GLint uPbr = glGetUniformLocation(program3d_, "u_pbr"), uMet = glGetUniformLocation(program3d_, "u_metallic"),
          uRough = glGetUniformLocation(program3d_, "u_roughness"), uNS = glGetUniformLocation(program3d_, "u_normalScale"),
          uEm = glGetUniformLocation(program3d_, "u_emissive"), uPush = glGetUniformLocation(program3d_, "u_shadowPush"),
          uWaves = glGetUniformLocation(program3d_, "u_waves"), uBlend = glGetUniformLocation(program3d_, "u_blend"),
          uRefr = glGetUniformLocation(program3d_, "u_refract"), uCaus = glGetUniformLocation(program3d_, "u_caustics");
    bool refractOn = false;   // só na tela, depois de copiar a cena opaca
    glUniform1i(glGetUniformLocation(program3d_, "u_scene"), 7);
    glUniform1f(glGetUniformLocation(program3d_, "u_time"), L.time);
    glUniform1i(glGetUniformLocation(program3d_, "u_nrmTex"), 2);
    glUniform1i(glGetUniformLocation(program3d_, "u_mrTex"), 3);
    glUniform1i(glGetUniformLocation(program3d_, "u_emTex"), 4);
    glUniform1i(glGetUniformLocation(program3d_, "u_aoTex"), 5);
    GLint uAoS = glGetUniformLocation(program3d_, "u_aoStrength");
    struct Extra { const char* has; const char* rect; GLenum unit; };
    const Extra extras[4] = {{"u_hasNrm", "u_nrmRect", GL_TEXTURE2}, {"u_hasMr", "u_mrRect", GL_TEXTURE3},
                             {"u_hasEm", "u_emRect", GL_TEXTURE4}, {"u_hasAo", "u_aoRect", GL_TEXTURE5}};
    auto sendMaterial = [&](const Batch3D& b) {
        const Material3D& m = b.mat;
        glUniform1f(uPbr, m.pbr ? 1.f : 0.f);
        glUniform1f(uMet, m.metallic);
        glUniform1f(uRough, m.roughness);
        glUniform1f(uNS, m.normalScale);
        glUniform3f(uEm, m.emissive.r, m.emissive.g, m.emissive.b);
        glUniform1f(uPush, b.shadowPush);
        glUniform1f(uAoS, m.aoStrength);
        glUniform1f(uWaves, m.waves);
        glUniform1f(uCaus, m.caustics);
        glUniform1f(uRefr, refractOn ? m.refract : 0.f);
        glUniform1f(uBlend, m.blend ? 1.f : 0.f);
        const int texs[4] = {m.normalTex, m.mrTex, m.emissiveTex, m.aoTex};
        for (int k = 0; k < 4; ++k) {
            const Entry* x = texs[k] >= 0 && texs[k] < (int)ents.size() ? ents[(size_t)texs[k]] : nullptr;
            glUniform1f(glGetUniformLocation(program3d_, extras[k].has), x ? 1.f : 0.f);
            glActiveTexture(extras[k].unit);
            glBindTexture(GL_TEXTURE_2D, x ? x->tex : white_);
            if (x) glUniform4f(glGetUniformLocation(program3d_, extras[k].rect), x->u0, x->v0, x->u1 - x->u0, x->v1 - x->v0);
        }
        glActiveTexture(GL_TEXTURE0);
    };
    glUniform3f(glGetUniformLocation(program3d_, "u_fogColor"), L.fog.r, L.fog.g, L.fog.b);
    glUniform1f(glGetUniformLocation(program3d_, "u_fogStart"), L.fogStart);
    glUniform1f(glGetUniformLocation(program3d_, "u_fogEnd"), L.fogEnd);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, shadows ? shadowTex_ : white_);
    glActiveTexture(GL_TEXTURE0);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_CULL_FACE);
    GLint uCut = glGetUniformLocation(program3d_, "u_cutout"), uLit = glGetUniformLocation(program3d_, "u_lit");
    GLint uMvp3 = glGetUniformLocation(program3d_, "u_mvp"), uEye3 = glGetUniformLocation(program3d_, "u_eye"),
          uUseEnv = glGetUniformLocation(program3d_, "u_useEnv"), uFogEnd = glGetUniformLocation(program3d_, "u_fogEnd");
    glUniform1i(glGetUniformLocation(program3d_, "u_env"), 6);
    auto copyScene = [&]() {
        if (!sceneTex_ || sceneW_ != w || sceneH_ != h) {
            if (!sceneTex_) glGenTextures(1, &sceneTex_);
            glBindTexture(GL_TEXTURE_2D, sceneTex_);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
            sceneW_ = w;
            sceneH_ = h;
        }
        glActiveTexture(GL_TEXTURE7);
        glBindTexture(GL_TEXTURE_2D, sceneTex_);
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
        glActiveTexture(GL_TEXTURE0);
    };
    auto drawBatches = [&]() {
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        glDisable(GL_CULL_FACE);
        for (int pass = 0; pass < 2; ++pass) {
            bool translucent = pass == 1;
            if (translucent && refractOn) copyScene();
            if (translucent) {
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                glDepthMask(GL_FALSE);
                glUniform1f(uCut, 0.01f);
                glUniform1f(uLit, 0.f);   // sombras redondas: sem iluminação
            } else {
                glDisable(GL_BLEND);
                glDepthMask(GL_TRUE);
                glUniform1f(uCut, 0.5f);   // sprites: pixel transparente não escreve profundidade
                glUniform1f(uLit, 1.f);
            }
            for (size_t bi = 0; bi < list.batches.size(); ++bi) {
                const Batch3D& b = list.batches[bi];
                if (b.translucent != translucent || b.shadowOnly || b.verts.empty()) continue;
                sendMaterial(b);
                // Transparentes iluminados (vidro, água) recebem luz; sombras redondas não.
                if (translucent) {
                    glUniform1f(uLit, b.mat.blend ? 1.f : 0.f);
                    glBlendFunc(GL_SRC_ALPHA, b.mat.additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
                }
                else glUniform1f(uCut, b.mat.cutoff >= 0 ? b.mat.cutoff : 0.5f);
                if (!translucent || b.mat.blend) sendLights(b);
                const Entry* e = b.tex >= 0 ? ents[(size_t)b.tex] : &whiteEntry;
                glBindTexture(GL_TEXTURE_2D, e->tex);
                glDrawArrays(GL_TRIANGLES, first[bi], (GLsizei)b.verts.size());
                ++drawCalls_;
            }
        }
    };

    // 3) Mapa de ambiente (reflexos): a cena vista de um ponto perto da câmera, nas 6 direções, num cubo.
    //    Atualiza uma face por quadro (todas se o ponto pulou longe); metais lisos refletem esse cubo.
    bool anyPbr = false;
    for (const Batch3D& b : list.batches) anyPbr = anyPbr || (b.mat.pbr && !b.shadowOnly && !b.verts.empty());
    bool useEnv = L.reflections && anyPbr && envSlot_ && ensureEnv();
    if (useEnv) {
        bool jump = envReady_ < 6 || (L.probe - envProbe_).length() > 128.f;
        int faces = jump ? 6 : 1;
        if (jump) { envProbe_ = L.probe; envReady_ = 0; envFace_ = 0; }
        else if (envFace_ == 0) envProbe_ = L.probe;   // novo ciclo: acompanha a câmera
        glActiveTexture(GL_TEXTURE6);
        glBindTexture(GL_TEXTURE_CUBE_MAP, 0);         // não lê o cubo enquanto desenha nele
        glActiveTexture(GL_TEXTURE0);
        glUniform1f(uUseEnv, 0.f);
        glUniform1f(uFogEnd, 0.f);                     // sem neblina no reflexo
        glUniform3f(uEye3, envProbe_.x, envProbe_.y, envProbe_.z);
        // Céu do reflexo: esfera com degradê por altura (horizonte -> alto), atrás de tudo.
        Batch3D skyB;
        {
            Color top = L.sky ? L.skyTop : list.clear, hor = L.sky ? L.skyHorizon : list.clear;
            const int RINGS = 8, SEG = 16;
            const float R = 3000.f, PI = 3.14159265f;
            auto pt = [&](int ri, int si) {
                float el = -PI / 2 + PI * (float)ri / RINGS, az = 2 * PI * (float)si / SEG;
                Vec3 d(std::cos(el) * std::cos(az), std::cos(el) * std::sin(az), std::sin(el));
                float k = clampf(d.z, 0.f, 1.f);
                Color c(hor.r + (top.r - hor.r) * k, hor.g + (top.g - hor.g) * k, hor.b + (top.b - hor.b) * k, 1);
                Vec3 p = envProbe_ + d * R;
                return Vertex3D{p.x, p.y, p.z, 0.5f, 0.5f, c.r, c.g, c.b, 1};
            };
            for (int ri = 0; ri < RINGS; ++ri)
                for (int si = 0; si < SEG; ++si) {
                    Vertex3D a = pt(ri, si), b = pt(ri, si + 1), c = pt(ri + 1, si + 1), d = pt(ri + 1, si);
                    skyB.verts.insert(skyB.verts.end(), {a, b, c, a, c, d});
                }
        }
        static const Vec3 dirs[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
        static const Vec3 ups[6] = {{0, -1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}, {0, -1, 0}, {0, -1, 0}};
        Mat4 proj = Mat4::perspective(3.14159265f * 0.5f, 1.f, 2.f, 4000.f);
        for (int i = 0; i < faces; ++i) {
            int f = jump ? i : envFace_;
            glBindFramebuffer(GL_FRAMEBUFFER, envFbo_);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + (GLenum)f, envTex_, 0);
            glViewport(0, 0, envSize_, envSize_);
            glClearColor(list.clear.r, list.clear.g, list.clear.b, 1.f);
            glClearDepthf(1.f);
            glDepthMask(GL_TRUE);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            Mat4 vp = proj * Mat4::lookAt(envProbe_, envProbe_ + dirs[f], ups[f]);
            glUniformMatrix4fv(uMvp3, 1, GL_FALSE, vp.m);
            // Céu primeiro, sem luz e sem escrever profundidade.
            glDisable(GL_DEPTH_TEST);
            glDisable(GL_BLEND);
            glDepthMask(GL_FALSE);
            glUniform1f(uCut, 0.f);
            glUniform1f(uLit, 0.f);
            sendMaterial(skyB);
            glBindTexture(GL_TEXTURE_2D, white_);
            glBindBuffer(GL_ARRAY_BUFFER, vbo_);   // o céu vai num buffer à parte (não sobrescreve o do quadro)
            uploadBatch(skyB, &whiteEntry);
            glDrawArrays(GL_TRIANGLES, 0, (GLsizei)skyB.verts.size());
            bindFrame(true);
            drawBatches();
            drawCalls_ += 1;
            ++envReady_;
        }
        if (!jump) envFace_ = (envFace_ + 1) % 6;
        glBindTexture(GL_TEXTURE_CUBE_MAP, envTex_);
        glGenerateMipmap(GL_TEXTURE_CUBE_MAP);   // níveis borrados = reflexo de superfícies ásperas
        glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFbo);
        glUniform1f(uFogEnd, L.fogEnd);
    }

    // 4) Tela: céu (degradê) e cena.
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFbo);
    glViewport(0, 0, w, h);
    glClearColor(list.clear.r, list.clear.g, list.clear.b, 1.f);
    glClearDepthf(1.f);
    glDepthMask(GL_TRUE);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (L.sky && program_) {
        glBindBuffer(GL_ARRAY_BUFFER, vbo_);   // degradê do céu num buffer à parte
        renderSkyGradient(L.skyTop, L.skyHorizon, L.horizonY, w, h);
    }
    glUseProgram(program3d_);
    bindFrame(true);
    glUniformMatrix4fv(uMvp3, 1, GL_FALSE, list.viewProj.m);
    glUniform3f(uEye3, L.eye.x, L.eye.y, L.eye.z);
    glUniform1f(uUseEnv, useEnv ? 1.f : 0.f);
    // Refração: copia a cena opaca (já desenhada) antes dos transparentes, se algum lote refrata.
    bool anyRefract = false;
    for (const Batch3D& b : list.batches) anyRefract = anyRefract || (b.mat.refract > 0 && !b.verts.empty());
    refractOn = anyRefract && refractSlot_ && L.refraction;
    glUniform2f(glGetUniformLocation(program3d_, "u_invScreen"), 1.f / (float)std::max(1, w), 1.f / (float)std::max(1, h));
    glActiveTexture(GL_TEXTURE6);
    glBindTexture(GL_TEXTURE_CUBE_MAP, useEnv ? envTex_ : 0);
    glActiveTexture(GL_TEXTURE0);
    drawBatches();
    glDepthMask(GL_TRUE);
    glDisable(GL_DEPTH_TEST);
    for (GLuint a = 0; a < 7; ++a) glDisableVertexAttribArray(a);
}

void GLRenderer::renderSkyGradient(Color top, Color horizon, float horizonY, int w, int h) {
    // Degradê do alto da tela até o horizonte (que acompanha a inclinação da câmera); abaixo, cor do
    // horizonte (o chão cobre o resto). Dois quads com cores por vértice no programa 2D.
    glUseProgram(program_);
    glUniform2f(uScreen_, (float)w, (float)h);
    glUniform1i(uTex_, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, white_);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    float W = (float)w, H = (float)h;
    float m = std::max(0.f, std::min(H, horizonY * H));
    // Cor do alto da tela: se o horizonte está baixo, o topo mostra o céu mais alto (cor cheia);
    // se o horizonte sai por cima, a tela inteira é horizonte.
    if (horizonY <= 0) top = horizon;
    const float v[] = {
        0, 0, 0, 0, top.r, top.g, top.b, 1,  W, 0, 0, 0, top.r, top.g, top.b, 1,  W, m, 0, 0, horizon.r, horizon.g, horizon.b, 1,
        0, 0, 0, 0, top.r, top.g, top.b, 1,  W, m, 0, 0, horizon.r, horizon.g, horizon.b, 1,  0, m, 0, 0, horizon.r, horizon.g, horizon.b, 1,
        0, m, 0, 0, horizon.r, horizon.g, horizon.b, 1,  W, m, 0, 0, horizon.r, horizon.g, horizon.b, 1,  W, H, 0, 0, horizon.r, horizon.g, horizon.b, 1,
        0, m, 0, 0, horizon.r, horizon.g, horizon.b, 1,  W, H, 0, 0, horizon.r, horizon.g, horizon.b, 1,  0, H, 0, 0, horizon.r, horizon.g, horizon.b, 1};
    const GLsizei stride = 8 * sizeof(float);
    glBufferData(GL_ARRAY_BUFFER, sizeof v, v, GL_STREAM_DRAW);
    glEnableVertexAttribArray((GLuint)aPos_);
    glEnableVertexAttribArray((GLuint)aUv_);
    glEnableVertexAttribArray((GLuint)aColor_);
    glVertexAttribPointer((GLuint)aPos_, 2, GL_FLOAT, GL_FALSE, stride, (const void*)0);
    glVertexAttribPointer((GLuint)aUv_, 2, GL_FLOAT, GL_FALSE, stride, (const void*)(2 * sizeof(float)));
    glVertexAttribPointer((GLuint)aColor_, 4, GL_FLOAT, GL_FALSE, stride, (const void*)(4 * sizeof(float)));
    glDrawArrays(GL_TRIANGLES, 0, 12);
    glDisableVertexAttribArray((GLuint)aPos_);
    glDisableVertexAttribArray((GLuint)aUv_);
    glDisableVertexAttribArray((GLuint)aColor_);
    ++drawCalls_;
}

} // namespace mg
