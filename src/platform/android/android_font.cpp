#include "platform/android/android_font.h"

#include <vector>

namespace smwplat {

namespace {
JNIEnv* jniEnv() { return static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv()); }
constexpr size_t kMaxCachedTextures = 400;
}  // namespace

AndroidFont::AndroidFont() { ok_ = setup(); }

// Finds com.smwport.FontBridge through the activity's class loader (a plain
// FindClass from a native thread cannot see application classes).
bool AndroidFont::setup() {
  JNIEnv* env = jniEnv();
  jobject activity = static_cast<jobject>(SDL_AndroidGetActivity());
  if (!env || !activity) return false;

  jclass activityCls = env->GetObjectClass(activity);
  jmethodID getLoader = env->GetMethodID(activityCls, "getClassLoader", "()Ljava/lang/ClassLoader;");
  jobject loader = env->CallObjectMethod(activity, getLoader);
  jclass loaderCls = env->FindClass("java/lang/ClassLoader");
  jmethodID loadClass = env->GetMethodID(loaderCls, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
  jstring name = env->NewStringUTF("com.smwport.FontBridge");
  jclass local = static_cast<jclass>(env->CallObjectMethod(loader, loadClass, name));

  bool good = local != nullptr && !env->ExceptionCheck();
  if (good) {
    bridge_ = static_cast<jclass>(env->NewGlobalRef(local));
    measure_ = env->GetStaticMethodID(bridge_, "measure", "(Ljava/lang/String;I)F");
    render_ = env->GetStaticMethodID(bridge_, "render", "(Ljava/lang/String;I)[I");
    good = measure_ != nullptr && render_ != nullptr && !env->ExceptionCheck();
  }
  if (env->ExceptionCheck()) env->ExceptionClear();

  env->DeleteLocalRef(name);
  if (local) env->DeleteLocalRef(local);
  env->DeleteLocalRef(loaderCls);
  if (loader) env->DeleteLocalRef(loader);
  env->DeleteLocalRef(activityCls);
  env->DeleteLocalRef(activity);
  return good;
}

float AndroidFont::width(const std::string& text, int scale) const {
  const int px = pixelSize(scale);
  const std::string k = key(text, px);
  const auto it = widths_.find(k);
  if (it != widths_.end()) return it->second;

  float w = float(text.size()) * float(px) * 0.55f;  // rough estimate if the bridge fails
  if (ok_) {
    JNIEnv* env = jniEnv();
    jstring s = env->NewStringUTF(text.c_str());
    const float measured = env->CallStaticFloatMethod(bridge_, measure_, s, jint(px));
    if (!env->ExceptionCheck()) w = measured;
    else env->ExceptionClear();
    env->DeleteLocalRef(s);
  }
  if (widths_.size() > 4 * kMaxCachedTextures) widths_.clear();
  widths_[k] = w;
  return w;
}

SDL_Texture* AndroidFont::texture(SDL_Renderer* renderer, const std::string& text, int px, int& w, int& h) {
  if (!ok_ || text.empty()) return nullptr;
  const std::string k = key(text, px);
  const auto it = textures_.find(k);
  if (it != textures_.end()) { w = it->second.w; h = it->second.h; return it->second.tex; }

  JNIEnv* env = jniEnv();
  jstring s = env->NewStringUTF(text.c_str());
  jintArray arr = static_cast<jintArray>(env->CallStaticObjectMethod(bridge_, render_, s, jint(px)));
  env->DeleteLocalRef(s);
  if (env->ExceptionCheck()) { env->ExceptionClear(); return nullptr; }
  if (!arr) return nullptr;

  const jsize len = env->GetArrayLength(arr);
  std::vector<jint> data(size_t(len > 0 ? len : 0));
  if (len > 2) env->GetIntArrayRegion(arr, 0, len, data.data());
  env->DeleteLocalRef(arr);
  if (len <= 2 || data[0] <= 0 || data[1] <= 0 || size_t(len) < size_t(2) + size_t(data[0]) * size_t(data[1]))
    return nullptr;

  if (textures_.size() >= kMaxCachedTextures) releaseTextures();

  // Smooth scaling for anti-aliased glyphs, then restore the game's filter hint.
  const char* previous = SDL_GetHint(SDL_HINT_RENDER_SCALE_QUALITY);
  const std::string restore = previous ? previous : "0";
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
  SDL_Texture* tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, data[0], data[1]);
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, restore.c_str());
  if (!tex) return nullptr;
  SDL_UpdateTexture(tex, nullptr, data.data() + 2, data[0] * int(sizeof(uint32_t)));
  SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);

  textures_[k] = Entry{tex, data[0], data[1]};
  w = data[0];
  h = data[1];
  return tex;
}

void AndroidFont::releaseTextures() {
  for (auto& kv : textures_)
    if (kv.second.tex) SDL_DestroyTexture(kv.second.tex);
  textures_.clear();
}

}  // namespace smwplat
