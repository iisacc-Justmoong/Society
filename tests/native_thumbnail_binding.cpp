#include "StorageMain.generated.h"
#include "Society/Native/NativeBackendWire.h"
#include "Society/Native/NativeThumbnailBinding.h"
#include "Society/Native/ThumbnailWorker.h"
#include <iiGUI>
#include <iiGUI/CompiledViewSource.h>
#include <iiJson>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QPointer>
#include <QProcess>
#include <QTemporaryDir>
#include <QThread>
#include <functional>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <vector>

namespace {
void check(bool condition, const char *message) { if (!condition) throw std::runtime_error(message); }
template<class T> T take(ii::core::Result<T> result) {
    if (!result) throw std::runtime_error(result.error().message);
    return std::move(*result);
}
void good(ii::core::Result<void> result) { if (!result) throw std::runtime_error(result.error().message); }
bool waitFor(const std::function<bool()> &condition) {
    QElapsedTimer elapsed; elapsed.start();
    while (!condition() && elapsed.elapsed() < 8000) {
        QCoreApplication::processEvents();
        QThread::msleep(5);
    }
    return condition();
}
struct Device final : ii::gui::PaintDevice {
    ii::gui::PaintCapabilities capabilities() const noexcept override {
        return {.api = ii::gui::GraphicsApi::vulkan, .hardware = true, .native_api = true,
                .backdrop = true, .shadow = true, .content_transform = true, .scene_sources = true};
    }
    ii::core::Result<void> begin_frame(const ii::gui::PaintFrameInfo &) override { return {}; }
    ii::core::Result<void> begin_scene(const ii::gui::PaintSceneInfo &) override { return {}; }
    ii::core::Result<void> end_scene() override { return {}; }
    ii::core::Result<void> begin_layer(const ii::gui::PaintLayerInfo &) override { return {}; }
    ii::core::Result<void> draw_panels(std::span<const ii::gui::Panel>) override { return {}; }
    ii::core::Result<void> draw_text(std::span<const ii::gui::TextRun>) override { return {}; }
    ii::core::Result<void> draw_images(std::span<const ii::gui::ImageRun>) override { return {}; }
    ii::core::Result<void> end_layer() override { return {}; }
    ii::core::Result<void> present() override { return {}; }
    void abort_frame() noexcept override {}
};
struct Icons final : lvui::IconSource {
    lvui::IconResult<std::shared_ptr<const lvui::IconAsset>> resolve(std::string_view) const override {
        return std::make_shared<const lvui::IconAsset>(lvui::IconAsset{R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="18" height="18"/>)svg"});
    }
    std::uint64_t revision() const noexcept override { return 1; }
};
std::string id(const ii::core::Value &value) {
    const auto field = value.find("id");
    check(field && field->get().get<std::string>(), "request id is missing");
    return field->get().get<std::string>()->get();
}
ii::core::Value parse(const char *json) {
    auto value=ii::json::parse(json); check(bool(value), "invalid test JSON");
    return society::native::detail::protocolValue<ii::core::Value>(*value);
}

void run(const QString &childExecutable) {
    using View=lvui_generated::StorageMain;
    const auto testRoot=qEnvironmentVariable("SOCIETY_TEST_OUTPUT_DIR");
    check(QDir::isAbsolutePath(testRoot) && QDir(testRoot).exists(), "test workspace is unavailable");
    QTemporaryDir fixture(QDir(testRoot).filePath("thumbnail-binding-XXXXXX"));
    check(fixture.isValid(), "cannot create thumbnail fixture");
    const auto imagePath=fixture.filePath("image.png");
    QImage image(128,64,QImage::Format_RGB32); image.fill(Qt::blue);
    check(image.save(imagePath,"PNG"), "cannot create test image");

    ii::runtime::EventLoop events;
    ii::runtime::FrameLoop frames(events);
    std::shared_ptr<View::Scope> scope;
    std::vector<ii::core::Value> sent;
    bool configuredBeforeOwner=false;
    const auto source=ii::gui::compiled_view_source([&](auto &widgets) {
        return View::build(widgets, {}, [&](auto &value) {
            configuredBeforeOwner=!scope;
            auto &model=value.backend_0;
            model.storageIconSource=std::make_shared<Icons>();
            model.onRequest=[&](ii::core::Value request) { sent.push_back(std::move(request)); return true; };
            model.resizeStorage(1100,664);
            model.receive(parse(R"({"type":"state","state":{"selectedContainer":"/fixture/Society"}})"));
        }, &scope);
    });
    std::optional<ii::gui::NativeView> embedded;
    auto view=take(ii::gui::PaintView::create(std::make_shared<Device>(), [&](auto &widgets) -> ii::core::Result<void> {
        auto content=ii::gui::NativeView::create(widgets, {}, "storage-native-host", {.source=source,.width=1100,.height=664});
        if (!content) return std::unexpected(content.error());
        embedded.emplace(std::move(*content)); return {};
    }, {}, ii::gui::PaintViewServices{.events=&events,.frames=&frames}));
    good(view->paint({1100,664}));
    check(configuredBeforeOwner && scope && embedded, "view scope ownership was not established after configure");
    auto &model=scope->backend_0;
    const auto openId=id(sent.back());
    model.receive(ii::core::Value(ii::core::Value::Object{{"type",ii::core::Value("result")},
        {"id",ii::core::Value(openId)},{"accepted",ii::core::Value(true)},
        {"directory",parse(R"({"path":"Files","generation":"g","revision":"r","status":"ready","count":1})")}}));
    const auto pageId=id(sent.back());
    model.receive(ii::core::Value(ii::core::Value::Object{{"type",ii::core::Value("result")},
        {"id",ii::core::Value(pageId)},{"accepted",ii::core::Value(true)},
        {"generation",ii::core::Value("g")},{"revision",ii::core::Value("r")},
        {"offset",ii::core::Value(0)},{"count",ii::core::Value(1)},
        {"entries",parse(R"([{"name":"image.png","path":"Files/image.png","directory":false,"suffix":"png"}])")}}));

    const std::weak_ptr<View::Scope> weak=scope;
    int completed=0;
    auto worker=std::make_shared<society::native::ThumbnailWorker>(childExecutable,
        [&](const std::string &row, const QImage &decoded) {
            if (decoded.isNull()) return;
            const auto raster=ii::gui::rgba_image(1,1,std::vector<std::uint8_t>{0,0,255,255});
            check(bool(raster), "cannot create result raster");
            if (auto live=weak.lock()) { live->backend_0.setGridThumbnail(row,*raster); ++completed; }
        });
    check(society::native::bindDesktopThumbnails(model,worker,[weak](const std::string &row) {
        const auto live=weak.lock(); return live && live->backend_0.thumbnailVisible(row);
    }), "cannot bind thumbnail service");
    auto resolved=[&] {
        const auto resolveId=id(sent.back());
        model.receive(ii::core::Value(ii::core::Value::Object{{"type",ii::core::Value("result")},
            {"id",ii::core::Value(resolveId)},{"accepted",ii::core::Value(true)},
            {"generation",ii::core::Value("g")},{"revision",ii::core::Value("r")},
            {"paths",ii::core::Value(ii::core::Value::Array{ii::core::Value(imagePath.toStdString())})}}));
    };

    good(take(embedded->content_item("storage-grid-mode")).activate());
    resolved();
    check(waitFor([&] { return QFile::exists(imagePath+".decoding"); }), "grid did not start the PNG decoder");
    QPointer<QProcess> active=worker->findChild<QProcess *>();
    check(active && active->state()!=QProcess::NotRunning, "decoder was not running");
    good(take(embedded->content_item("storage-list-mode")).activate());
    check(waitFor([&] { return !active || active->state()==QProcess::NotRunning; }), "list did not stop the decoder");
    check(completed==0 && !QFile::exists(imagePath+".finished"), "cancelled decoder produced a stale result");

    QFile release(imagePath+".release");
    check(release.open(QIODevice::WriteOnly) && release.write("continue")>0, "cannot release follow-up decode");
    release.close();
    good(take(embedded->content_item("storage-grid-mode")).activate());
    resolved();
    check(waitFor([&] { return completed==1; }), "later grid request did not complete");
    check(QFile::exists(imagePath+".finished") && model.gridRows.get().front().hasThumbnail,
          "later grid result was not attached to its row");
}
}

int main(int argc,char **argv) {
    QCoreApplication application(argc,argv);
    try { check(argc==2, "expected the fixture decoder executable"); run(QString::fromLocal8Bit(argv[1])); return 0; }
    catch (const std::exception &error) { std::cerr << error.what() << '\n'; return 1; }
}
