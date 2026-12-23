// @Author      ：幸运锦鲤
// @Time        : 2026-12-05
// @version     : C++
// @Update time : 2026-12-23
// @Description : DirectML OCR 后端实现

#include "SnapCoveOcrBackend.h"

#include <snapcove/SnapCoveLog.h>

#include <dml_provider_factory.h>
#include <dxgi1_6.h>
#include <onnxruntime_cxx_api.h>

#include <cv_compat.hpp>
#include <db_geometry.hpp>
#include <kernels.hpp>

#include <QFile>
#include <QFileInfo>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace snapcove
{

namespace
{

namespace cvc = rpocr::detail::cvc;
namespace kernels = rpocr::detail::kernels;

constexpr int kRecBatchSize = 1;
constexpr int kClsBatchSize = 8;
constexpr int kWidthAlign = 32;

struct SnapCoveOrtDmlAdapter
{
    int index = -1;
    std::wstring name;
    std::uint64_t dedicatedVideoMemory = 0;
};

SnapCoveOrtDmlAdapter snapCoveOrtChooseDmlAdapter()
{
    SnapCoveOrtDmlAdapter best;
    IDXGIFactory1* factory = nullptr;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&factory))))
    {
        return best;
    }
    for (UINT index = 0;; ++index)
    {
        IDXGIAdapter1* adapter = nullptr;
        const HRESULT result = factory->EnumAdapters1(index, &adapter);
        if (result == DXGI_ERROR_NOT_FOUND)
        {
            break;
        }
        if (FAILED(result) || !adapter)
        {
            break;
        }
        DXGI_ADAPTER_DESC1 description{};
        const bool described = SUCCEEDED(adapter->GetDesc1(&description));
        adapter->Release();
        if (!described || (description.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0)
        {
            continue;
        }
        const std::uint64_t dedicated = description.DedicatedVideoMemory;
        if (best.index < 0 || dedicated > best.dedicatedVideoMemory)
        {
            best.index = int(index);
            best.name.assign(description.Description);
            best.dedicatedVideoMemory = dedicated;
        }
    }
    factory->Release();
    return best;
}

bool snapCoveOrtProfile()
{
    static const bool enabled = qEnvironmentVariableIsSet("SNAPCOVE_OCR_PROFILE");
    return enabled;
}

double snapCoveOrtMs(std::chrono::steady_clock::time_point start)
{
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
        .count();
}

struct SnapCoveOrtBox
{
    std::array<rpocr::Point, 4> p{};
    float score = 0.F;
};

struct SnapCoveOrtCrop
{
    std::vector<std::uint8_t> rgb;
    int w = 0;
    int h = 0;
};

struct SnapCoveOrtClsOutcome
{
    int label = -1;
    float score = 0.F;
    bool rotated = false;
};

int snapCoveOrtAlignUp(int value, int alignment)
{
    return ((value + alignment - 1) / alignment) * alignment;
}

std::pair<int, int> snapCoveOrtDetInputSize(const rpocr::Image& image, int limitSideLen)
{
    const int limit = std::max(32, limitSideLen);
    double ratio = 1.0;
    const int maxSide = std::max(image.width, image.height);
    if (maxSide > limit)
    {
        ratio = double(limit) / double(maxSide);
    }
    const auto snap = [ratio](int side)
    {
        const int resized = static_cast<int>(side * ratio);
        return std::max(32, int(std::nearbyint(static_cast<double>(resized) / 32.0) * 32));
    };
    return {snap(image.width), snap(image.height)};
}

std::vector<float> snapCoveOrtDetInput(const rpocr::Image& image, int width, int height)
{
    std::vector<std::uint8_t> resized(std::size_t(width) * height * 3);
    cvc::ResizeLinear8u(image.rgb.data(), image.width, image.height, std::size_t(image.width) * 3,
                        3, resized.data(), width, height, std::size_t(width) * 3);

    std::array<std::array<float, 256>, 3> lut{};
    lut[0] = cvc::DetNormalizeTable(0.485F, 0.229F);
    lut[1] = cvc::DetNormalizeTable(0.456F, 0.224F);
    lut[2] = cvc::DetNormalizeTable(0.406F, 0.225F);

    std::vector<float> output(std::size_t(3) * width * height);
    const std::size_t plane = std::size_t(width) * height;
    float* const blue = output.data();
    float* const green = blue + plane;
    float* const red = green + plane;
    const std::uint8_t* rgb = resized.data();
    for (std::size_t i = 0; i < plane; ++i, rgb += 3)
    {
        blue[i] = lut[0][rgb[2]];
        green[i] = lut[1][rgb[1]];
        red[i] = lut[2][rgb[0]];
    }
    return output;
}

std::vector<SnapCoveOrtBox> snapCoveOrtDbPost(const float* probability, int h, int w, int dstW,
                                              int dstH, const SnapCoveOcrBackendConfig& config)
{
    if (!probability || h <= 0 || w <= 0 || dstW <= 0 || dstH <= 0)
    {
        return {};
    }

    std::vector<std::uint8_t> mask(std::size_t(w) * h);
    kernels::BuildDetectorMask(mask.data(), probability, h, w, config.detThreshold,
                               config.detUseDilation);

    const std::array<int, 8> dx{-1, 0, 1, -1, 1, -1, 0, 1};
    const std::array<int, 8> dy{-1, -1, -1, 0, 0, 1, 1, 1};
    std::vector<SnapCoveOrtBox> out;
    out.reserve(64);
    std::vector<int> queue;
    queue.reserve(256);
    std::vector<int> rowMin;
    std::vector<int> rowMax;
    std::vector<std::array<long long, 2>> pts;
    std::vector<std::array<long long, 2>> hull;
    std::vector<int> contour;
    const double boxThresh = rpocr::detail::ShortestDouble(config.detBoxThreshold);
    const double unclipRatio = rpocr::detail::ShortestDouble(config.detUnclipRatio);
    int examined = 0;
    constexpr int candidateLimit = 1000000000;
    for (int sy = 0; sy < h && examined < candidateLimit; ++sy)
    {
        for (int sx = 0; sx < w && examined < candidateLimit; ++sx)
        {
            const auto start = std::size_t(sy) * w + sx;
            if (mask[start] != 1)
            {
                continue;
            }
            ++examined;
            queue.clear();
            queue.push_back(int(start));
            mask[start] = 2;
            std::size_t head{};
            int minY = sy;
            int maxY = sy;
            while (head < queue.size())
            {
                const int value = queue[head++];
                const int y = value / w;
                const int x = value % w;
                minY = std::min(minY, y);
                maxY = std::max(maxY, y);
                for (int k = 0; k < 8; ++k)
                {
                    const int nx = x + dx[k];
                    const int ny = y + dy[k];
                    if (nx >= 0 && nx < w && ny >= 0 && ny < h)
                    {
                        const auto ni = std::size_t(ny) * w + nx;
                        if (mask[ni] == 1)
                        {
                            mask[ni] = 2;
                            queue.push_back(int(ni));
                        }
                    }
                }
            }

            const int rows = maxY - minY + 1;
            rowMin.assign(std::size_t(rows), w);
            rowMax.assign(std::size_t(rows), -1);
            for (const int value : queue)
            {
                const int y = value / w - minY;
                const int x = value % w;
                rowMin[std::size_t(y)] = std::min(rowMin[std::size_t(y)], x);
                rowMax[std::size_t(y)] = std::max(rowMax[std::size_t(y)], x);
            }
            pts.clear();
            for (int r = 0; r < rows; ++r)
            {
                pts.push_back({rowMin[std::size_t(r)], r + minY});
                if (rowMax[std::size_t(r)] != rowMin[std::size_t(r)])
                {
                    pts.push_back({rowMax[std::size_t(r)], r + minY});
                }
            }
            std::sort(pts.begin(), pts.end());
            hull.assign(pts.size() * 2, {0, 0});
            std::size_t k = 0;
            const auto cross = [](const std::array<long long, 2>& o,
                                  const std::array<long long, 2>& a,
                                  const std::array<long long, 2>& b)
            { return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]); };
            for (std::size_t i = 0; i < pts.size(); ++i)
            {
                while (k >= 2 && cross(hull[k - 2], hull[k - 1], pts[i]) <= 0)
                {
                    --k;
                }
                hull[k++] = pts[i];
            }
            for (std::size_t i = pts.size() - 1, t = k + 1; i-- > 0;)
            {
                while (k >= t && cross(hull[k - 2], hull[k - 1], pts[i]) <= 0)
                {
                    --k;
                }
                hull[k++] = pts[i];
            }
            hull.resize(k > 1 ? k - 1 : k);
            std::size_t first = 0;
            for (std::size_t i = 0; i < hull.size(); ++i)
            {
                if (hull[i][0] == sx && hull[i][1] == sy)
                {
                    first = i;
                    break;
                }
            }
            const std::size_t m = hull.size();
            contour.resize(m * 2);
            for (std::size_t i = 0; i < m; ++i)
            {
                const auto& point = hull[(first + m - i) % m];
                contour[2 * i] = int(point[0]);
                contour[2 * i + 1] = int(point[1]);
            }
            float xy[8];
            float score = 0.F;
            if (!rpocr::detail::Rapidocr3DbBox(contour.data(), int(m), probability, h, w, dstW,
                                               dstH, boxThresh, unclipRatio, xy, &score))
            {
                continue;
            }
            SnapCoveOrtBox box;
            for (int i = 0; i < 4; ++i)
            {
                box.p[std::size_t(i)] = rpocr::Point{xy[2 * i], xy[2 * i + 1]};
            }
            box.score = score;
            out.push_back(box);
        }
    }

    std::stable_sort(out.begin(), out.end(), [](const SnapCoveOrtBox& a, const SnapCoveOrtBox& b)
                     { return a.p[0].y < b.p[0].y; });
    const std::size_t n = out.size();
    std::vector<std::size_t> line(n, 0);
    for (std::size_t i = 1; i < n; ++i)
    {
        line[i] = line[i - 1] + ((out[i].p[0].y - out[i - 1].p[0].y) >= 10.F ? 1 : 0);
    }
    std::vector<std::size_t> order(n);
    for (std::size_t i = 0; i < n; ++i)
    {
        order[i] = i;
    }
    std::stable_sort(order.begin(), order.end(),
                     [&](std::size_t a, std::size_t b)
                     {
                         if (line[a] != line[b])
                         {
                             return line[a] < line[b];
                         }
                         return out[a].p[0].x < out[b].p[0].x;
                     });
    std::vector<SnapCoveOrtBox> sorted;
    sorted.reserve(n);
    for (std::size_t i : order)
    {
        sorted.push_back(out[i]);
    }
    out.swap(sorted);
    return out;
}

rpocr::Result snapCoveOrtMakeResult(const SnapCoveOrtBox& box, std::string text, float confidence)
{
    rpocr::Result result;
    result.text = std::move(text);
    result.confidence = confidence;
    float minX = box.p[0].x;
    float maxX = minX;
    float minY = box.p[0].y;
    float maxY = minY;
    for (int i = 0; i < 4; ++i)
    {
        result.box[i] = {int(std::lround(box.p[i].x)), int(std::lround(box.p[i].y))};
        minX = std::min(minX, box.p[i].x);
        maxX = std::max(maxX, box.p[i].x);
        minY = std::min(minY, box.p[i].y);
        maxY = std::max(maxY, box.p[i].y);
    }
    result.bbox = {int(std::lround(minX)), int(std::lround(minY)), int(std::lround(maxX - minX)),
                   int(std::lround(maxY - minY))};
    return result;
}

void snapCoveOrtRotate180(SnapCoveOrtCrop& crop)
{
    const std::size_t pixels = std::size_t(crop.w) * std::size_t(crop.h);
    std::uint8_t* p = crop.rgb.data();
    for (std::size_t a = 0, b = pixels; a + 1 < b; ++a)
    {
        --b;
        for (int c = 0; c < 3; ++c)
        {
            std::swap(p[a * 3 + c], p[b * 3 + c]);
        }
    }
}

std::vector<std::string> snapCoveOrtReadDict(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        throw std::runtime_error("cannot open dictionary " + path.toStdString());
    }
    const QByteArray bytes = file.readAll();
    const auto rawLines = bytes.split('\n');
    std::vector<std::string> out{""};
    for (qsizetype index = 0; index < rawLines.size(); ++index)
    {
        QByteArray line = rawLines.at(index);
        if (line.endsWith('\r'))
        {
            line.chop(1);
        }
        if (index == rawLines.size() - 1 && line.isEmpty() && bytes.endsWith('\n'))
        {
            continue;
        }
        out.push_back(line.toStdString());
    }
    out.push_back(" ");
    return out;
}

class SnapCoveDirectMlBackend final : public SnapCoveOcrBackend
{
  public:
    SnapCoveDirectMlBackend(const SnapCoveOcrBackendConfig& config, QString* error)
        : config_(config)
    {
        try
        {
            load();
            dict_ = snapCoveOrtReadDict(config_.dictModel);
        }
        catch (const std::exception& exception)
        {
            if (error)
            {
                *error = QString::fromUtf8(exception.what());
            }
            det_.reset();
            rec_.reset();
            cls_.reset();
            env_.reset();
        }
    }

    bool valid() const
    {
        return env_ && det_ && rec_ && !dict_.empty();
    }

    std::vector<rpocr::Result> recognize(const rpocr::Image& image) override;

    QString name() const override
    {
        return QStringLiteral("DirectML GPU");
    }

    QString note() const override
    {
        if (adapter_.name.empty())
        {
            return QStringLiteral("ONNX Runtime DirectML / PP-OCRv6 medium");
        }
        return QStringLiteral("ONNX Runtime DirectML / PP-OCRv6 medium / %1")
            .arg(QString::fromWCharArray(adapter_.name.c_str()));
    }

    bool gpuActive() const override
    {
        return true;
    }

    bool cpuOnly() const override
    {
        return false;
    }

  private:
    void load()
    {
        adapter_ = snapCoveOrtChooseDmlAdapter();
        if (adapter_.index < 0)
        {
            throw std::runtime_error("未找到可用的硬件 GPU 适配器");
        }
        env_ = std::make_unique<Ort::Env>(ORT_LOGGING_LEVEL_ERROR, "SnapCoveOcr");
        det_ = createSession(config_.detModel);
        rec_ = createSession(config_.recModel);
        if (config_.useCls && QFileInfo::exists(config_.clsModel))
        {
            cls_ = createSession(config_.clsModel);
        }
        queryNames(*det_, detInput_, detOutput_);
        queryNames(*rec_, recInput_, recOutput_);
        if (cls_)
        {
            queryNames(*cls_, clsInput_, clsOutput_);
        }
    }

    std::unique_ptr<Ort::Session> createSession(const QString& path)
    {
        Ort::SessionOptions options;
        options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        options.SetExecutionMode(ExecutionMode::ORT_SEQUENTIAL);
        options.DisableMemPattern();
        options.SetIntraOpNumThreads(std::max(1, config_.threads));
        Ort::ThrowOnError(OrtSessionOptionsAppendExecutionProvider_DML(options, adapter_.index));
        const std::wstring widePath = path.toStdWString();
        return std::make_unique<Ort::Session>(*env_, widePath.c_str(), options);
    }

    static void queryNames(Ort::Session& session, std::string& input, std::string& output)
    {
        Ort::AllocatorWithDefaultOptions allocator;
        auto inputName = session.GetInputNameAllocated(0, allocator);
        auto outputName = session.GetOutputNameAllocated(0, allocator);
        input = inputName.get();
        output = outputName.get();
    }

    std::vector<float> runSession(Ort::Session& session, const std::string& inputName,
                                  const std::string& outputName, const std::vector<float>& input,
                                  const std::vector<int64_t>& shape,
                                  std::vector<int64_t>* outputShape)
    {
        const char* inputNames[] = {inputName.c_str()};
        const char* outputNames[] = {outputName.c_str()};
        auto tensor = Ort::Value::CreateTensor<float>(memoryInfo_, const_cast<float*>(input.data()),
                                                      input.size(), shape.data(), shape.size());
        auto outputs =
            session.Run(Ort::RunOptions{nullptr}, inputNames, &tensor, 1, outputNames, 1);
        if (outputs.empty())
        {
            throw std::runtime_error("ONNX Runtime returned no output");
        }
        const auto info = outputs[0].GetTensorTypeAndShapeInfo();
        if (outputShape)
        {
            *outputShape = info.GetShape();
        }
        const float* data = outputs[0].GetTensorData<float>();
        const std::size_t count = info.GetElementCount();
        return std::vector<float>(data, data + count);
    }

    void classify(std::vector<SnapCoveOrtCrop>& crops,
                  std::vector<SnapCoveOrtClsOutcome>& outcomes);
    void recognizeCrops(const rpocr::Image& image, const std::vector<SnapCoveOrtBox>& boxes,
                        std::vector<rpocr::Result>& results);

    SnapCoveOcrBackendConfig config_;
    std::unique_ptr<Ort::Env> env_;
    std::unique_ptr<Ort::Session> det_;
    std::unique_ptr<Ort::Session> rec_;
    std::unique_ptr<Ort::Session> cls_;
    std::string detInput_;
    std::string detOutput_;
    std::string recInput_;
    std::string recOutput_;
    std::string clsInput_;
    std::string clsOutput_;
    std::vector<std::string> dict_;
    SnapCoveOrtDmlAdapter adapter_;
    Ort::MemoryInfo memoryInfo_ = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
};

void SnapCoveDirectMlBackend::classify(std::vector<SnapCoveOrtCrop>& crops,
                                       std::vector<SnapCoveOrtClsOutcome>& outcomes)
{
    const auto profileStart = std::chrono::steady_clock::now();
    outcomes.assign(crops.size(), SnapCoveOrtClsOutcome{});
    if (!cls_ || crops.empty())
    {
        return;
    }

    const int clsHeight = 80;
    const int clsWidth = 160;
    const auto lut = cvc::RecNormalizeTable(0.5F, 0.5F);
    const std::size_t stride = std::size_t(3) * clsHeight * clsWidth;

    for (std::size_t first = 0; first < crops.size(); first += kClsBatchSize)
    {
        const std::size_t count = std::min<std::size_t>(kClsBatchSize, crops.size() - first);
        std::vector<float> input(count * stride, 0.F);
        for (std::size_t k = 0; k < count; ++k)
        {
            const SnapCoveOrtCrop& crop = crops[first + k];
            if (crop.w <= 0 || crop.h <= 0)
            {
                continue;
            }
            const int resizedW = cvc::RecResizedWidth(crop.w, crop.h, clsHeight, clsWidth);
            std::vector<std::uint8_t> resized(std::size_t(resizedW) * clsHeight * 3);
            cvc::ResizeLinear8u(crop.rgb.data(), crop.w, crop.h, std::size_t(crop.w) * 3, 3,
                                resized.data(), resizedW, clsHeight, std::size_t(resizedW) * 3);
            float* const blue = input.data() + k * stride;
            float* const green = blue + std::size_t(clsHeight) * clsWidth;
            float* const red = green + std::size_t(clsHeight) * clsWidth;
            for (int y = 0; y < clsHeight; ++y)
            {
                const std::uint8_t* rgb = resized.data() + std::size_t(y) * resizedW * 3;
                const std::size_t row = std::size_t(y) * clsWidth;
                for (int x = 0; x < resizedW; ++x, rgb += 3)
                {
                    blue[row + x] = lut[rgb[2]];
                    green[row + x] = lut[rgb[1]];
                    red[row + x] = lut[rgb[0]];
                }
            }
        }

        const std::vector<int64_t> shape{static_cast<int64_t>(count), 3, clsHeight, clsWidth};
        std::vector<int64_t> outputShape;
        const std::vector<float> logits =
            runSession(*cls_, clsInput_, clsOutput_, input, shape, &outputShape);
        if (outputShape.size() != 2 || outputShape[0] != static_cast<int64_t>(count) ||
            outputShape[1] < 1)
        {
            throw std::runtime_error("classifier output [N, classes] not found");
        }
        const std::size_t classes = static_cast<std::size_t>(outputShape[1]);
        for (std::size_t k = 0; k < count; ++k)
        {
            const float* row = logits.data() + k * classes;
            std::size_t best = 0;
            for (std::size_t c = 1; c < classes; ++c)
            {
                if (row[c] > row[best])
                {
                    best = c;
                }
            }
            const bool rotate = best == 1 && row[best] > 0.9F;
            outcomes[first + k] = {int(best), row[best], rotate};
            if (rotate)
            {
                snapCoveOrtRotate180(crops[first + k]);
            }
        }
    }
    if (snapCoveOrtProfile())
    {
        std::fprintf(stderr, "ocr_dml cls_ms=%.1f crops=%zu\n", snapCoveOrtMs(profileStart),
                     crops.size());
    }
}

void SnapCoveDirectMlBackend::recognizeCrops(const rpocr::Image& image,
                                             const std::vector<SnapCoveOrtBox>& boxes,
                                             std::vector<rpocr::Result>& results)
{
    const auto profileStart = std::chrono::steady_clock::now();
    const std::size_t n = boxes.size();
    std::vector<SnapCoveOrtCrop> crops(n);
    for (std::size_t i = 0; i < n; ++i)
    {
        float pts[8];
        for (int k = 0; k < 4; ++k)
        {
            pts[2 * k] = boxes[i].p[std::size_t(k)].x;
            pts[2 * k + 1] = boxes[i].p[std::size_t(k)].y;
        }
        cvc::RotateCropImage(image.rgb.data(), image.width, image.height, pts, crops[i].rgb,
                             crops[i].w, crops[i].h);
    }

    std::vector<SnapCoveOrtClsOutcome> orientation;
    classify(crops, orientation);
    const auto classifyEnd = std::chrono::steady_clock::now();

    std::vector<std::size_t> order;
    order.reserve(n);
    for (std::size_t index = 0; index < n; ++index)
    {
        if (crops[index].w > 0 && crops[index].h > 0)
        {
            order.push_back(index);
        }
    }
    std::stable_sort(order.begin(), order.end(),
                     [&](std::size_t a, std::size_t b)
                     {
                         return crops[a].w / static_cast<double>(crops[a].h) <
                                crops[b].w / static_cast<double>(crops[b].h);
                     });

    results.assign(n, rpocr::Result{});
    const auto lut = cvc::RecNormalizeTable(0.5F, 0.5F);
    const std::size_t recStridePerPixel = 3;
    const std::size_t validCount = order.size();

    for (std::size_t first = 0; first < validCount; first += kRecBatchSize)
    {
        const std::size_t count = std::min<std::size_t>(kRecBatchSize, validCount - first);
        double maxRatio = 320.0 / 48.0;
        for (std::size_t k = 0; k < count; ++k)
        {
            const SnapCoveOrtCrop& crop = crops[order[first + k]];
            maxRatio = std::max(maxRatio, crop.w / static_cast<double>(crop.h));
        }
        int width = int(std::ceil(config_.recHeight * maxRatio));
        width = std::min(std::max(width, 320), std::max(1, config_.recMaxWidth));
        width = std::min(snapCoveOrtAlignUp(width, kWidthAlign), std::max(1, config_.recMaxWidth));

        const std::size_t stride = std::size_t(3) * config_.recHeight * width;
        std::vector<float> input(count * stride, 0.F);
        for (std::size_t k = 0; k < count; ++k)
        {
            const SnapCoveOrtCrop& crop = crops[order[first + k]];
            const int resizedW = cvc::RecResizedWidth(crop.w, crop.h, config_.recHeight, width);
            std::vector<std::uint8_t> resized(std::size_t(resizedW) * config_.recHeight * 3);
            cvc::ResizeLinear8u(crop.rgb.data(), crop.w, crop.h, std::size_t(crop.w) * 3, 3,
                                resized.data(), resizedW, config_.recHeight,
                                std::size_t(resizedW) * 3);
            float* const blue = input.data() + k * stride;
            float* const green = blue + std::size_t(config_.recHeight) * width;
            float* const red = green + std::size_t(config_.recHeight) * width;
            for (int y = 0; y < config_.recHeight; ++y)
            {
                const std::uint8_t* rgb = resized.data() + std::size_t(y) * resizedW * 3;
                const std::size_t row = std::size_t(y) * width;
                for (int x = 0; x < resizedW; ++x, rgb += recStridePerPixel)
                {
                    blue[row + x] = lut[rgb[2]];
                    green[row + x] = lut[rgb[1]];
                    red[row + x] = lut[rgb[0]];
                }
            }
        }

        const std::vector<int64_t> shape{static_cast<int64_t>(count), 3, config_.recHeight, width};
        std::vector<int64_t> outputShape;
        const std::vector<float> logits =
            runSession(*rec_, recInput_, recOutput_, input, shape, &outputShape);
        if (snapCoveOrtProfile())
        {
            std::fprintf(stderr, "ocr_dml rec_batch count=%zu width=%d\n", count, width);
        }
        if (outputShape.size() != 3 || outputShape[0] != static_cast<int64_t>(count) ||
            outputShape[1] <= 0 || outputShape[2] <= 0)
        {
            throw std::runtime_error("recognizer output [N, T, C] not found");
        }
        const int steps = int(outputShape[1]);
        const std::size_t classes = std::size_t(outputShape[2]);

        for (std::size_t k = 0; k < count; ++k)
        {
            const float* row = logits.data() + k * std::size_t(steps) * classes;
            std::string text;
            float sum = 0.F;
            int kept = 0;
            int previous = -1;
            std::vector<int> cols;
            std::vector<float> probs;
            for (int s = 0; s < steps; ++s)
            {
                std::size_t best = 0;
                const float* values = row + std::size_t(s) * classes;
                for (std::size_t c = 1; c < classes; ++c)
                {
                    if (values[c] > values[best])
                    {
                        best = c;
                    }
                }
                const int index = int(best);
                if (index < 0 || index >= int(dict_.size()))
                {
                    throw std::runtime_error("dictionary vocab does not match recognition model");
                }
                if (index != 0 && index != previous)
                {
                    text += dict_[std::size_t(index)];
                    sum += values[best];
                    ++kept;
                    cols.push_back(s);
                    probs.push_back(values[best]);
                }
                previous = index;
            }

            const std::size_t index = order[first + k];
            rpocr::Result& result = results[index];
            result = snapCoveOrtMakeResult(boxes[index], std::move(text),
                                           kept > 0 ? sum / float(kept) : 0.F);
            result.cls_label = orientation[index].label;
            result.cls_score = orientation[index].score;
            result.rotated_180 = orientation[index].rotated;
            result.rec_steps = steps;
            result.char_cols = std::move(cols);
            result.char_probs = std::move(probs);
            result.crop_width = crops[index].w;
            result.crop_height = crops[index].h;
            result.rec_max_wh_ratio = width / double(config_.recHeight);
        }
    }
    if (snapCoveOrtProfile())
    {
        std::fprintf(stderr, "ocr_dml crop_cls_ms=%.1f rec_ms=%.1f\n", snapCoveOrtMs(profileStart),
                     snapCoveOrtMs(classifyEnd));
    }
}

std::vector<rpocr::Result> SnapCoveDirectMlBackend::recognize(const rpocr::Image& image)
{
    const auto profileStart = std::chrono::steady_clock::now();
    if (!valid() || image.empty())
    {
        return {};
    }

    const auto [detWidth, detHeight] = snapCoveOrtDetInputSize(image, config_.detLimitSideLen);
    const auto detPreStart = std::chrono::steady_clock::now();
    const std::vector<float> detInput = snapCoveOrtDetInput(image, detWidth, detHeight);
    const auto detPreEnd = std::chrono::steady_clock::now();
    const std::vector<int64_t> detShape{1, 3, detHeight, detWidth};
    std::vector<int64_t> detOutputShape;
    const std::vector<float> probability =
        runSession(*det_, detInput_, detOutput_, detInput, detShape, &detOutputShape);
    const auto detEnd = std::chrono::steady_clock::now();
    if (detOutputShape.size() != 4 || detOutputShape[1] != 1 || detOutputShape[2] != detHeight ||
        detOutputShape[3] != detWidth)
    {
        throw std::runtime_error("unexpected detector output shape");
    }

    const std::vector<SnapCoveOrtBox> boxes = snapCoveOrtDbPost(
        probability.data(), detHeight, detWidth, image.width, image.height, config_);
    if (snapCoveOrtProfile())
    {
        std::fprintf(stderr, "ocr_dml det=%dx%d pre_ms=%.1f run_ms=%.1f db_ms=%.1f boxes=%zu\n",
                     detWidth, detHeight, snapCoveOrtMs(detPreStart), snapCoveOrtMs(detPreEnd),
                     snapCoveOrtMs(detEnd), boxes.size());
    }
    std::vector<rpocr::Result> results;
    recognizeCrops(image, boxes, results);
    if (snapCoveOrtProfile())
    {
        std::fprintf(stderr, "ocr_dml total_ms=%.1f\n", snapCoveOrtMs(profileStart));
    }
    return results;
}

}

std::unique_ptr<SnapCoveOcrBackend>
snapCoveCreateDirectMlOcrBackend(const SnapCoveOcrBackendConfig& config, QString* error)
{
    auto backend = std::make_unique<SnapCoveDirectMlBackend>(config, error);
    if (!backend->valid())
    {
        return nullptr;
    }
    return backend;
}

}
