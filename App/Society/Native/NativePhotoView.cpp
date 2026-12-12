#include "NativePhotoView.h"
#include "NativePhotoGalleryControls.h"
#include "StoragePhotos.generated.h"
#include <iiGUI/CompiledViewSource.h>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <stdexcept>

namespace society::native {
namespace {
bool loadCatalog(lvui::native::AppStrings &strings,const char *language) {
    const auto tag=QString::fromLatin1(language);
    QFile file(QStringLiteral(":/iiPhotoLibrary/native-strings/")+tag+QStringLiteral(".json"));
    if (!file.open(QIODevice::ReadOnly) || file.size()>static_cast<qint64>(lvui::native::AppStrings::maximum_catalog_bytes)) return false;
    QJsonParseError error;
    const auto document=QJsonDocument::fromJson(file.readAll(),&error);
    if (error.error!=QJsonParseError::NoError || !document.isObject()) return false;
    const auto catalog=document.object();
    const auto locale=catalog.value("locale").toString();
    if ((locale!=tag && !locale.startsWith(tag+QLatin1Char('-'))) || !catalog.value("strings").isObject()) return false;
    lvui::native::AppStrings::Entries entries;
    const auto values=catalog.value("strings").toObject();
    for (auto it=values.begin();it!=values.end();++it) {
        if (!it.value().isString()) return false;
        entries.emplace(it.key().toStdString(),it.value().toString().toStdString());
    }
    if (locale!=tag && !strings.replace_catalog(language,entries)) return false;
    return bool(strings.replace_catalog(locale.toStdString(),std::move(entries)));
}
}
NativePhotoView makeNativePhotoView(PhotoPreviewResolver::Loader loader,
                                    std::function<std::vector<std::string>()> clipboardFiles,
                                    std::function<void()> openMenu) {
    using namespace iiPhotoLibrary::presentation;
    auto model=std::make_shared<PhotoViewModel>();
    model->hide();
    auto strings=std::make_shared<lvui::native::AppStrings>();
    if (!loadCatalog(*strings,"en") || !loadCatalog(*strings,"ko")) throw std::runtime_error("Photo view strings are unavailable");
    const auto locale=QLocale().bcp47Name().toStdString();
    (void)strings->set_locale(locale.empty()?"en":locale);
    auto previews=std::make_shared<PhotoPreviewResolver>(PhotoPreviewResolver::Limits{.entries=256,.bytes=64ull*1024*1024},std::move(loader));
    auto images=std::make_shared<lvui::native::ImageServices<ii::gui::RasterImage>>();
    images->resolver.set(previews);
    auto source=ii::gui::compiled_view_source([model,strings,images,clipboardFiles=std::move(clipboardFiles),
                                               openMenu=std::move(openMenu)](ii::gui::WidgetBuilder &widgets) {
        NativePhotoGalleryControls actions;
        actions.canPaste=bool(clipboardFiles);
        if (openMenu) actions.showMenu=openMenu;
        actions.showInformation=[model] {showNativePhotoInformation(*model);};
        actions.paste=[model,clipboardFiles] {
            if (clipboardFiles) pasteNativePhotoFiles(*model,clipboardFiles());
        };
        const auto factories=lvui::native::BackendFactories{}.with_app_strings(strings)
            .with<PhotoBackend>([model]{return PhotoBackend(model);})
            .with<NativePhotoGalleryControls>([actions]{return actions;})
            .with<std::shared_ptr<lvui::native::ImageServices<ii::gui::RasterImage>>>([images]{return images;});
        return lvui_generated::StoragePhotos::build(widgets,{}, {},nullptr,factories);
    });
    return {std::move(model),std::move(previews),std::move(source)};
}
}
