// SPDX-License-Identifier: MIT
#include "npu_reference.h"
#include <android/NeuralNetworks.h>
#include <jni.h>
#include <atomic>
#include <cerrno>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <fstream>
#include <iomanip>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <unistd.h>

namespace {
using Clock = std::chrono::steady_clock;
double ms(Clock::duration d) { return std::chrono::duration<double, std::milli>(d).count(); }
struct Report {
    std::ostringstream out; std::string path;
    explicit Report(std::string p): path(std::move(p)) { out << std::fixed << std::setprecision(6); }
    void checkpoint() {
        if (path.empty()) return;
        std::string temp = path + ".tmp";
        std::ofstream f(temp, std::ios::binary | std::ios::trunc); f << out.str(); f.close();
        if (f) std::rename(temp.c_str(), path.c_str());
    }
};
#define NN_FUNCTIONS(F) \
 F(ANeuralNetworks_getDeviceCount, count) F(ANeuralNetworks_getDevice, device) \
 F(ANeuralNetworksDevice_getName, name) F(ANeuralNetworksDevice_getType, type) \
 F(ANeuralNetworksDevice_getVersion, version) F(ANeuralNetworksDevice_getFeatureLevel, level) \
 F(ANeuralNetworksModel_create, modelCreate) F(ANeuralNetworksModel_free, modelFree) \
 F(ANeuralNetworksModel_addOperand, operand) F(ANeuralNetworksModel_setOperandValue, value) \
 F(ANeuralNetworksModel_addOperation, operation) F(ANeuralNetworksModel_identifyInputsAndOutputs, io) \
 F(ANeuralNetworksModel_finish, modelFinish) \
 F(ANeuralNetworksModel_getSupportedOperationsForDevices, supported) \
 F(ANeuralNetworksCompilation_createForDevices, compile) \
 F(ANeuralNetworksCompilation_setPreference, preference) F(ANeuralNetworksCompilation_finish, compileFinish) \
 F(ANeuralNetworksCompilation_free, compileFree) F(ANeuralNetworksExecution_create, execution) \
 F(ANeuralNetworksExecution_free, executionFree) F(ANeuralNetworksExecution_setInput, input) \
 F(ANeuralNetworksExecution_setOutput, output) F(ANeuralNetworksExecution_compute, compute)
struct Api {
    void* handle = nullptr;
#define MEMBER(fn, field) decltype(&fn) field = nullptr;
    NN_FUNCTIONS(MEMBER)
#undef MEMBER
    int (*executionTimeout)(ANeuralNetworksExecution*, uint64_t) = nullptr;
    int (*compilationTimeout)(ANeuralNetworksCompilation*, uint64_t) = nullptr;
    int (*measure)(ANeuralNetworksExecution*, bool) = nullptr;
    int (*duration)(const ANeuralNetworksExecution*, int32_t, uint64_t*) = nullptr;
    bool load(std::ostream& o) {
        handle = dlopen("libneuralnetworks.so", RTLD_NOW | RTLD_LOCAL);
        if (!handle) { const char* e = dlerror(); o << "NNAPI_UNAVAILABLE: " << (e ? e : "dlopen failed") << '\n'; return false; }
#define RESOLVE(fn, field) field = reinterpret_cast<decltype(field)>(dlsym(handle, #fn)); if (!field) { o << "MISSING_API=" #fn "\n"; return false; }
        NN_FUNCTIONS(RESOLVE)
#undef RESOLVE
        executionTimeout = reinterpret_cast<decltype(executionTimeout)>(dlsym(handle, "ANeuralNetworksExecution_setTimeout"));
        compilationTimeout = reinterpret_cast<decltype(compilationTimeout)>(dlsym(handle, "ANeuralNetworksCompilation_setTimeout"));
        measure = reinterpret_cast<decltype(measure)>(dlsym(handle, "ANeuralNetworksExecution_setMeasureTiming"));
        duration = reinterpret_cast<decltype(duration)>(dlsym(handle, "ANeuralNetworksExecution_getDuration"));
        return true;
    }
    ~Api() { if (handle) dlclose(handle); }
};
void check(int rc, const char* step) { if (rc) throw std::runtime_error(std::string(step) + " rc=" + std::to_string(rc)); }
std::string readNode(const std::string& path, size_t limit = 8192) {
    int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) return "UNAVAILABLE errno=" + std::to_string(errno) + " " + std::strerror(errno);
    std::string value; char data[1024]; bool error = false;
    while (value.size() <= limit) {
        ssize_t n = read(fd, data, std::min(sizeof(data), limit + 1 - value.size()));
        if (n == 0) break;
        if (n < 0) { if (errno == EINTR) continue; value += " READ_ERROR errno=" + std::to_string(errno); error = true; break; }
        value.append(data, size_t(n));
    }
    close(fd);
    bool truncated = value.size() > limit; if (truncated) value.resize(limit);
    return std::string(truncated ? "TRUNCATED " : error ? "INCOMPLETE " : value.empty() ? "EMPTY " : "READ ") + value;
}
std::vector<std::string> neuralPaths() {
    std::vector<std::string> paths; std::set<std::string> seen;
    DIR* d = opendir("/sys/class/devfreq"); if (!d) return paths;
    while (auto e = readdir(d)) {
        if (e->d_name[0] == '.') continue;
        std::string path = std::string("/sys/class/devfreq/") + e->d_name;
        std::string label = path + ' ' + readNode(path + "/name", 256);
        std::transform(label.begin(), label.end(), label.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        if (label.find("npu") == std::string::npos && label.find("dsp") == std::string::npos) continue;
        char* canonical = realpath(path.c_str(), nullptr); std::string key = canonical ? canonical : path; free(canonical);
        if (seen.insert(key).second) paths.push_back(path);
        if (paths.size() == 16) break;
    }
    closedir(d); std::sort(paths.begin(), paths.end()); return paths;
}
void snapshot(Report& r, const std::vector<std::string>& paths, const char* label) {
    r.out << "\n[SYSFS " << label << "]\n";
    if (paths.empty()) r.out << "NO_VISIBLE_NEURAL_DEVFREQ: nao identifica ausencia de hardware.\n";
    for (const auto& p : paths) {
        char* canonical = realpath(p.c_str(), nullptr);
        r.out << "PATH=" << p << " CANONICAL=" << (canonical ? canonical : "UNAVAILABLE") << '\n'; free(canonical);
        for (const char* f : {"name", "cur_freq", "max_freq", "available_frequencies", "time_in_state"})
            r.out << p << '/' << f << "\n" << readNode(p + '/' + f) << '\n';
    }
    r.checkpoint();
}
struct Sampler {
    std::atomic<bool> stopped{false}; std::mutex mutex; std::condition_variable cv;
    std::thread thread; std::ostringstream samples;
    explicit Sampler(std::vector<std::string> paths) {
        thread = std::thread([this, paths = std::move(paths)] {
            auto start = Clock::now(); unsigned n = 0;
            std::unique_lock<std::mutex> lock(mutex);
            while (!stopped && n < 96) {
                lock.unlock();
                for (const auto& p : paths) {
                    std::string v = readNode(p + "/cur_freq", 128);
                    std::replace(v.begin(), v.end(), '\n', ' ');
                    samples << "SAMPLE " << n << " monotonic_ms=" << ms(Clock::now() - start) << " path=" << p << " value=" << v << '\n';
                }
                ++n; lock.lock(); cv.wait_for(lock, std::chrono::milliseconds(50), [this]{ return stopped.load(); });
            }
        });
    }
    void stop() { stopped = true; cv.notify_all(); if (thread.joinable()) thread.join(); }
    ~Sampler() { stop(); }
};
struct Graph {
    Api& api; npu_lab::Shape shape; ANeuralNetworksModel* model = nullptr; ANeuralNetworksCompilation* compilation = nullptr;
    std::vector<uint8_t> weights, biases;
    Graph(Api& a, npu_lab::Shape s): api(a), shape(s) {}
    ~Graph() { if (compilation) api.compileFree(compilation); if (model) api.modelFree(model); }
    bool build(const ANeuralNetworksDevice* device, std::ostream& o) {
        auto s = shape; unsigned bytes = s.half ? 2 : 4;
        weights.resize(s.channels * 27 * bytes); biases.resize(s.channels * bytes);
        for (unsigned c = 0; c < s.channels; ++c) {
            npu_lab::store(biases.data(), c, s.half, float(int(c % 5) - 2) / 8);
            for (unsigned y = 0; y < 3; ++y) for (unsigned x = 0; x < 3; ++x) for (unsigned i = 0; i < 3; ++i)
                npu_lab::store(weights.data(), ((c * 3 + y) * 3 + x) * 3 + i, s.half, float(npu_lab::weightInteger(c, y, x, i)) / 8);
        }
        check(api.modelCreate(&model), "model_create");
        auto operand = [&](std::vector<uint32_t> dims, bool scalar = false) {
            ANeuralNetworksOperandType t{}; t.type = scalar ? ANEURALNETWORKS_INT32 : s.half ? ANEURALNETWORKS_TENSOR_FLOAT16 : ANEURALNETWORKS_TENSOR_FLOAT32;
            t.dimensionCount = uint32_t(dims.size()); t.dimensions = dims.empty() ? nullptr : dims.data();
            check(api.operand(model, &t), "add_operand");
        };
        operand({1, s.height, s.width, 3}); operand({s.channels, 3, 3, 3}); operand({s.channels});
        operand({}, true); operand({}, true); operand({}, true); operand({}, true);
        operand({1, s.height, s.width, s.channels});
        check(api.value(model, 1, weights.data(), weights.size()), "weights");
        check(api.value(model, 2, biases.data(), biases.size()), "bias");
        int32_t same = 1, stride = 1, activation = ANEURALNETWORKS_FUSED_NONE;
        check(api.value(model, 3, &same, 4), "padding"); check(api.value(model, 4, &stride, 4), "stride_x");
        check(api.value(model, 5, &stride, 4), "stride_y"); check(api.value(model, 6, &activation, 4), "activation");
        uint32_t inputs[] = {0, 1, 2, 3, 4, 5, 6}, output = 7, input = 0;
        check(api.operation(model, ANEURALNETWORKS_CONV_2D, 7, inputs, 1, &output), "conv2d");
        check(api.io(model, 1, &input, 1, &output), "model_io"); check(api.modelFinish(model), "model_finish");
        bool supported = false; check(api.supported(model, &device, 1, &supported), "supported_operations");
        o << "CONV2D_SUPPORTED=" << supported << '\n'; if (!supported) return false;
        check(api.compile(model, &device, 1, &compilation), "compile_exclusive_device");
        check(api.preference(compilation, ANEURALNETWORKS_PREFER_SUSTAINED_SPEED), "preference");
        if (api.compilationTimeout) o << "COMPILATION_TIMEOUT_5S_RC=" << api.compilationTimeout(compilation, 5000000000ull) << '\n';
        auto t = Clock::now(); check(api.compileFinish(compilation), "compile_finish"); o << "COMPILE_MS=" << ms(Clock::now()-t) << '\n'; return true;
    }
};
struct Job {
    npu_lab::Guarded input, output; std::vector<float> reference; uint64_t inputHash;
    Job(npu_lab::Shape s, unsigned seed): input(size_t(s.width)*s.height*3*(s.half?2:4)), output(size_t(s.width)*s.height*s.channels*(s.half?2:4)) {
        for (size_t i = 0; i < size_t(s.width)*s.height*3; ++i) npu_lab::store(input.data(), i, s.half, float(npu_lab::inputInteger(i, seed))/16);
        inputHash = npu_lab::hash(input.data(), input.bytes()); reference.resize(size_t(s.width)*s.height*s.channels);
        for (unsigned y = 0; y < s.height; ++y) for (unsigned x = 0; x < s.width; ++x) for (unsigned c = 0; c < s.channels; ++c)
            reference[(size_t(y)*s.width+x)*s.channels+c] = npu_lab::expected(s, y, x, c, seed);
    }
};
struct Execution {
    Api& api; ANeuralNetworksExecution* ptr = nullptr; int timeoutRc = -1, timingRc = -1;
    Execution(Api& a, Graph& g, Job& j): api(a) {
        check(api.execution(g.compilation, &ptr), "execution_create");
        // Cleanup also covers setup failure in the constructor.
        try {
            check(api.input(ptr, 0, nullptr, j.input.data(), j.input.bytes()), "set_input");
            check(api.output(ptr, 0, nullptr, j.output.data(), j.output.bytes()), "set_output");
            if (api.executionTimeout) timeoutRc = api.executionTimeout(ptr, 5000000000ull);
            if (api.measure) timingRc = api.measure(ptr, true);
        } catch (...) { api.executionFree(ptr); ptr = nullptr; throw; }
    }
    ~Execution() { if (ptr) api.executionFree(ptr); }
};
struct Timing { double wall = 0; uint64_t hardware = UINT64_MAX, driver = UINT64_MAX; int rc = -1, hwRc = -1, driverRc = -1; };
bool phase(Graph& g, std::vector<std::unique_ptr<Job>>& jobs, unsigned workers, unsigned round, Report& r, double& total) {
    std::vector<std::unique_ptr<Execution>> execs; std::vector<Timing> times(jobs.size());
    for (auto& j : jobs) { j->output.poison(g.shape.half); execs.emplace_back(new Execution(g.api, g, *j)); }
    std::mutex m; std::condition_variable cv; unsigned ready = 0; bool go = false;
    std::atomic<size_t> next{0}; std::atomic<bool> failed{false}; std::vector<std::thread> threads;
    for (unsigned w = 0; w < workers; ++w) threads.emplace_back([&] {
        { std::unique_lock<std::mutex> lock(m); ++ready; cv.notify_all(); cv.wait(lock, [&]{ return go; }); }
        while (!failed) {
            size_t i = next++; if (i >= jobs.size()) break;
            auto start = Clock::now(); auto& t = times[i]; t.rc = g.api.compute(execs[i]->ptr); t.wall = ms(Clock::now() - start);
            if (t.rc) { failed = true; break; }
            if (g.api.duration && execs[i]->timingRc == 0) {
                t.hwRc = g.api.duration(execs[i]->ptr, ANEURALNETWORKS_DURATION_ON_HARDWARE, &t.hardware);
                t.driverRc = g.api.duration(execs[i]->ptr, ANEURALNETWORKS_DURATION_IN_DRIVER, &t.driver);
            }
        }
    });
    { std::unique_lock<std::mutex> lock(m); cv.wait(lock, [&]{ return ready == workers; }); }
    auto start = Clock::now(); { std::lock_guard<std::mutex> lock(m); go = true; } cv.notify_all();
    for (auto& t : threads) t.join(); total = ms(Clock::now() - start);
    r.out << "PHASE round=" << round << " workers=" << workers << " jobs=" << jobs.size() << " wall_ms=" << total << '\n';
    bool pass = !failed;
    for (size_t i = 0; i < jobs.size(); ++i) {
        auto& j = *jobs[i]; auto v = npu_lab::validate(j.input, j.inputHash, j.output, j.reference, g.shape.half);
        pass = pass && times[i].rc == 0 && v.pass(); auto& t = times[i];
        r.out << "JOB " << i << " rc=" << t.rc << " compute_wall_ms=" << t.wall
              << " mismatch=" << v.mismatches << " nonfinite=" << v.nonfinite << " max_abs_error=" << v.maxError
              << " guards=" << v.guards << " input_intact=" << v.inputIntact
              << " timing_rc=" << execs[i]->timingRc << " timeout_rc=" << execs[i]->timeoutRc
              << " hardware_rc=" << t.hwRc << " hardware_ns=";
        if (t.hwRc == 0 && t.hardware != UINT64_MAX) r.out << t.hardware; else r.out << "UNAVAILABLE";
        r.out << " driver_rc=" << t.driverRc << " driver_ns=";
        if (t.driverRc == 0 && t.driver != UINT64_MAX) r.out << t.driver; else r.out << "UNAVAILABLE";
        r.out << '\n';
    }
    r.out << "PHASE_RESULT=" << (pass ? "PASS" : "FAIL_STOP") << '\n'; r.checkpoint(); return pass;
}
std::string scan(bool inventory, const std::string& checkpoint) {
    Report r(checkpoint); r.out << "[NPU / DSP ACCESS v0.14]\nuid=" << getuid() << " pid=" << getpid()
        << "\nConsultas somente leitura; sem root, alteracoes de clocks ou APIs privadas.\n"
        << "NNAPI device != cluster fisico. Um backend enn pode gerenciar varios blocos.\n";
    auto paths = neuralPaths(); snapshot(r, paths, "BEFORE");
    for (const char* p : {"/vendor/lib64/libenn_user_lib.so", "/vendor/lib64/libenn_public_api_cpp.so", "/vendor/lib64/libenn_engine.so", "/vendor/lib64/libnpu_compiler.so", "/dev/vertex0"}) {
        int rc = access(p, R_OK); int error = errno; r.out << "PATH_READ_ACCESS " << p << " rc=" << rc << " errno=" << (rc ? error : 0) << '\n';
    }
    Api a; if (!a.load(r.out)) { r.checkpoint(); return r.out.str(); }
    uint32_t n = 0; check(a.count(&n), "device_count"); r.out << "\nNNAPI_DEVICE_COUNT=" << n << '\n';
    if (n > 64) throw std::runtime_error("Unreasonable device count");
    std::vector<const ANeuralNetworksDevice*> accelerators;
    for (uint32_t i = 0; i < n; ++i) {
        ANeuralNetworksDevice* d = nullptr; const char *name = nullptr, *version = nullptr; int32_t type = 0; int64_t level = 0;
        check(a.device(i, &d), "device"); check(a.name(d, &name), "device_name"); check(a.type(d, &type), "device_type");
        int vr = a.version(d, &version), lr = a.level(d, &level);
        r.out << "DEVICE " << i << " name=" << (name ? name : "UNAVAILABLE") << " type=" << type
              << " version_rc=" << vr << " version=" << (version ? version : "UNAVAILABLE") << " feature_level_rc=" << lr << " feature_level=" << level << '\n';
        if (type == ANEURALNETWORKS_DEVICE_ACCELERATOR && accelerators.size() < 4) accelerators.push_back(d);
        else r.out << "EXECUTION_SKIPPED: apenas tipo ACCELERATOR; CPU/GPU/OTHER nao selecionados.\n";
    }
    r.out << "ACCELERATOR_BACKENDS=" << accelerators.size()
          << "\nNPU0_NPU1_DSP_MAPPING=UNDETERMINED: nomes/clocks nao sao contagem de nucleos.\n";
    r.checkpoint(); if (inventory) return r.out.str();
    if (accelerators.empty()) { r.out << "NO_EXPOSED_ACCELERATOR: nao implica ausencia fisica.\n"; r.checkpoint(); return r.out.str(); }
    r.out << "\nGrafo proprio: uma CONV_2D 3x3 SAME, NHWC 3->8/12, sem ativacao. Pesos racionais fixos, NAO rede treinada.\n"
          << "Selecao exclusiva de um ACCELERATOR por vez; fallback CPU da NNAPI desativado.\n"
          << "O interior do driver ENN nao e instrumentado; PASS nao atribui trabalho a NPU0/NPU1/DSP.\n"
          << "Preparacao, referencia CPU, compilacao e validacao fora das fases medidas.\n"
          << "Wall da fase inclui despacho/thread/consulta de duracoes. Ordem S,P,P,S; sem controle termico/frequencia.\n";
    const npu_lab::Shape shapes[] = {{64,64,8,false},{64,64,12,false},{64,64,8,true},{64,64,12,true},{160,90,8,true},{160,90,12,true}};
    auto budget = Clock::now();
    for (auto d : accelerators) for (auto s : shapes) {
        if (ms(Clock::now() - budget) > 45000) { r.out << "BUDGET_STOP: restantes nao executados.\n"; r.checkpoint(); return r.out.str(); }
        const char* name = nullptr; a.name(d, &name);
        r.out << "\nMODEL backend=" << (name ? name : "?") << " input=" << s.width << 'x' << s.height
              << " output_channels=" << s.channels << " precision=" << (s.half ? "FP16" : "FP32") << '\n'; r.checkpoint();
        try {
            Graph g(a, s); if (!g.build(d, r.out)) { r.out << "MODEL_RESULT=SKIP_UNSUPPORTED\n"; r.checkpoint(); continue; }
            std::vector<std::unique_ptr<Job>> jobs; for (unsigned seed = 1; seed <= 8; ++seed) jobs.emplace_back(new Job(s, seed));
            double total = 0;
            // One full, checked warmup. The later four phases have eight distinct inputs each.
            { std::vector<std::unique_ptr<Job>> warm; warm.emplace_back(new Job(s, 101));
              if (!phase(g, warm, 1, 0, r, total)) { r.out << "PROBE_RESULT=FAIL_STOP\n"; r.checkpoint(); return r.out.str(); } }
            snapshot(r, paths, "PRE_EXECUTION"); Sampler sampler(paths);
            double sequential = 0, parallel = 0;
            const unsigned order[] = {1,2,2,1}; bool ok = true;
            for (unsigned round = 0; round < 4; ++round) {
                if (!phase(g, jobs, order[round], round+1, r, total)) { ok = false; break; }
                (order[round] == 1 ? sequential : parallel) += total;
            }
            sampler.stop(); r.out << sampler.samples.str(); snapshot(r, paths, "POST_EXECUTION");
            if (!ok) { r.out << "PROBE_RESULT=FAIL_STOP\n"; r.checkpoint(); return r.out.str(); }
            r.out << "MODEL_RESULT=PASS sequential_total_ms=" << sequential << " parallel_total_ms=" << parallel
                  << " sequential_over_parallel=" << (parallel > 0 ? sequential/parallel : 0)
                  << "\nCONCURRENCY_IS_NOT_CLUSTER_PROOF. No FPS/upscaling/WMMA claim.\n"; r.checkpoint();
        } catch (const std::exception& e) {
            r.out << "MODEL_RESULT=API_ERROR_STOP " << e.what() << '\n'; r.checkpoint(); return r.out.str();
        }
    }
    r.out << "PROBE_RESULT=COMPLETED; consulte PASS/SKIP por modelo. Unidades sysfs preservadas; leituras sequenciais a 50ms podem perder atividade curta.\n";
    r.checkpoint(); return r.out.str();
}
}
extern "C" JNIEXPORT jbyteArray JNICALL Java_dev_xclipse_gpulab_Native_scanNpu(JNIEnv* env, jclass, jboolean inventory, jstring path) {
    std::string filename;
    if (path) { const char* p = env->GetStringUTFChars(path, nullptr); if (!p) return nullptr; filename = p; env->ReleaseStringUTFChars(path, p); }
    std::string output;
    try { output = scan(inventory, filename); }
    catch (const std::exception& e) {
        std::ifstream in(filename, std::ios::binary); std::ostringstream partial; partial << in.rdbuf();
        output = partial.str() + "\nPROBE_RESULT=ERROR " + e.what() + "\n";
    }
    auto result = env->NewByteArray(jsize(output.size())); if (result) env->SetByteArrayRegion(result, 0, jsize(output.size()), reinterpret_cast<const jbyte*>(output.data())); return result;
}
