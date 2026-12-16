// JniBridge.cpp - funções nativas de com.motorgrafico.runtime.NativeBridge.
// Compila no Android (NDK) e também em Linux com o jni.h do JDK, o que permite
// testar a ponte numa JVM de desktop (ver engine/tests/jni).
#include <jni.h>

#include <string>

#include "EngineApi.h"

using mg::EngineApi;

namespace {

// Lê a string como UTF-16 e converte para UTF-8 padrão (GetStringUTFChars devolve
// "modified UTF-8", que codifica emoji de forma diferente).
std::string str(JNIEnv* env, jstring s) {
    if (!s) return {};
    jsize n = env->GetStringLength(s);
    const jchar* c = env->GetStringChars(s, nullptr);
    std::string out;
    out.reserve((size_t)n);
    for (jsize i = 0; i < n; ++i) {
        unsigned cp = c[i];
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < n && c[i + 1] >= 0xDC00 && c[i + 1] <= 0xDFFF) {
            cp = 0x10000 + ((cp - 0xD800) << 10) + (c[i + 1] - 0xDC00);
            ++i;
        }
        if (cp < 0x80) out += (char)cp;
        else if (cp < 0x800) { out += (char)(0xC0 | (cp >> 6)); out += (char)(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) {
            out += (char)(0xE0 | (cp >> 12)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F));
        } else {
            out += (char)(0xF0 | (cp >> 18)); out += (char)(0x80 | ((cp >> 12) & 0x3F));
            out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F));
        }
    }
    env->ReleaseStringChars(s, c);
    return out;
}

// Converte UTF-8 -> UTF-16 (pares substitutos para emoji) e cria a jstring.
jstring jstr(JNIEnv* env, const std::string& s) {
    std::u16string u;
    u.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i];
        unsigned cp;
        int len;
        if (c < 0x80) { cp = c; len = 1; }
        else if ((c >> 5) == 6) { cp = c & 0x1F; len = 2; }
        else if ((c >> 4) == 14) { cp = c & 0x0F; len = 3; }
        else if ((c >> 3) == 30) { cp = c & 0x07; len = 4; }
        else { cp = 0xFFFD; len = 1; }
        if (i + (size_t)len > s.size()) { cp = 0xFFFD; len = 1; }
        for (int k = 1; k < len; ++k) cp = (cp << 6) | ((unsigned char)s[i + (size_t)k] & 0x3F);
        i += (size_t)len;
        if (cp >= 0x10000) {
            cp -= 0x10000;
            u.push_back((char16_t)(0xD800 + (cp >> 10)));
            u.push_back((char16_t)(0xDC00 + (cp & 0x3FF)));
        } else {
            u.push_back((char16_t)cp);
        }
    }
    return env->NewString(reinterpret_cast<const jchar*>(u.data()), (jsize)u.size());
}

} // namespace

#define MG_FN(ret, name) extern "C" JNIEXPORT ret JNICALL Java_com_motorgrafico_runtime_NativeBridge_##name

MG_FN(jstring, createProject)(JNIEnv* env, jclass, jstring dir, jstring name) {
    return jstr(env, EngineApi::get().createProject(str(env, dir), str(env, name)));
}
MG_FN(jstring, createDemo)(JNIEnv* env, jclass, jstring dir) {
    return jstr(env, EngineApi::get().createDemo(str(env, dir)));
}

MG_FN(jstring, createTemplate)(JNIEnv* env, jclass, jstring dir, jstring kind, jstring name) {
    return jstr(env, EngineApi::get().createTemplate(str(env, dir), str(env, kind), str(env, name)));
}
MG_FN(jstring, assistantPlan)(JNIEnv* env, jclass, jstring text, jstring style) {
    return jstr(env, EngineApi::get().assistantPlan(str(env, text), str(env, style)));
}
MG_FN(jstring, createAssistant)(JNIEnv* env, jclass, jstring dir, jstring plan, jstring name) {
    return jstr(env, EngineApi::get().createAssistant(str(env, dir), str(env, plan), str(env, name)));
}
MG_FN(jstring, openProject)(JNIEnv* env, jclass, jstring dir) {
    return jstr(env, EngineApi::get().openProject(str(env, dir)));
}
MG_FN(jstring, saveProject)(JNIEnv* env, jclass) { return jstr(env, EngineApi::get().saveProject()); }
MG_FN(jstring, getProject)(JNIEnv* env, jclass) { return jstr(env, EngineApi::get().getProject()); }
MG_FN(jstring, getProjectLite)(JNIEnv* env, jclass) { return jstr(env, EngineApi::get().getProjectLite()); }
MG_FN(jstring, setProject)(JNIEnv* env, jclass, jstring json) {
    return jstr(env, EngineApi::get().setProject(str(env, json)));
}
MG_FN(jstring, catalog)(JNIEnv* env, jclass) { return jstr(env, EngineApi::get().catalogJson()); }
MG_FN(jstring, studio)(JNIEnv* env, jclass, jstring json) { return jstr(env, EngineApi::get().studio(str(env, json))); }
MG_FN(jstring, blueprintCatalog)(JNIEnv* env, jclass) { return jstr(env, EngineApi::get().blueprintCatalog()); }
MG_FN(jstring, blueprintCheck)(JNIEnv* env, jclass, jstring bp, jstring all) {
    return jstr(env, EngineApi::get().blueprintCheck(str(env, bp), str(env, all)));
}
MG_FN(jstring, blueprintRepair)(JNIEnv* env, jclass, jstring bp) {
    return jstr(env, EngineApi::get().blueprintRepair(str(env, bp)));
}
MG_FN(jstring, blueprintExamples)(JNIEnv* env, jclass) { return jstr(env, EngineApi::get().blueprintExamples()); }
MG_FN(jstring, command)(JNIEnv* env, jclass, jstring json) {
    return jstr(env, EngineApi::get().command(str(env, json)));
}
MG_FN(void, touch)(JNIEnv*, jclass, jint action, jint id, jfloat x, jfloat y) {
    EngineApi::get().touch(action, id, x, y);
}
MG_FN(jstring, surfaceCreated)(JNIEnv* env, jclass) { return jstr(env, EngineApi::get().surfaceCreated()); }
MG_FN(void, surfaceChanged)(JNIEnv*, jclass, jint w, jint h, jfloat density) {
    EngineApi::get().surfaceChanged(w, h, density);
}
MG_FN(void, drawFrame)(JNIEnv*, jclass) { EngineApi::get().drawFrame(); }
MG_FN(jstring, startPlay)(JNIEnv* env, jclass, jstring scene) {
    return jstr(env, EngineApi::get().startPlay(str(env, scene)));
}
MG_FN(void, stopPlay)(JNIEnv*, jclass) { EngineApi::get().stopPlay(); }
MG_FN(void, setAxis)(JNIEnv*, jclass, jfloat x, jfloat y) {
    EngineApi::get().setAxis(x, y);
}

MG_FN(void, setInput)(JNIEnv* env, jclass, jstring action, jboolean down) {
    EngineApi::get().setInput(str(env, action), down == JNI_TRUE);
}
MG_FN(jstring, pollGame)(JNIEnv* env, jclass) { return jstr(env, EngineApi::get().pollGame()); }
MG_FN(jstring, gameCommand)(JNIEnv* env, jclass, jstring json) {
    return jstr(env, EngineApi::get().gameCommand(str(env, json)));
}
MG_FN(jstring, imageInfo)(JNIEnv* env, jclass, jstring path) {
    return jstr(env, EngineApi::get().imageInfo(str(env, path)));
}
