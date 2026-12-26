#include "../embed.h"
#include <jni.h>
#include <cstdlib>
#include <unistd.h>
extern "C" JNIEXPORT jint JNICALL Java_org_example_runtime_Host_run(JNIEnv *env, jclass, jstring home, jstring lib) {
    auto utf8 = [env](jstring arg) {
        const char *q = env->GetStringUTFChars(arg, nullptr);
        std::string s(q);
        env->ReleaseStringUTFChars(arg, q);
        return s;
    };
    const std::string root = utf8(home);
    setenv("HOME", root.c_str(), 1);
    if (chdir(root.c_str())) return 1;
    return runExample(root, utf8(lib) + "/libcounter.so", root + "/result.json");
}
