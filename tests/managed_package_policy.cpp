#include "Society/Environment/ManagedPackagePolicy.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <stdexcept>

namespace {
void check(bool value, const char *message) {
    if (!value) throw std::runtime_error(message);
}

void write(const QString &path, const QByteArray &bytes) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate) || file.write(bytes) != bytes.size())
        throw std::runtime_error("Could not create policy fixture");
}
}

int main(int argc, char **argv) {
    if (argc == 5 && QByteArray(argv[1]) == "--inspect") {
        QFile listing(QString::fromLocal8Bit(argv[3]));
        if (!listing.open(QIODevice::ReadOnly)) return 2;
        return validateManagedPackageLayout(QString::fromLocal8Bit(argv[2])).isEmpty() &&
            validateManagedPayloadListing(listing.readAll(), QString::fromLocal8Bit(argv[4])) ? 0 : 1;
    }
    QTemporaryDir root(QStringLiteral(SOCIETY_POLICY_TEST_RESOURCES "/.managed-policy-XXXXXX"));
    check(root.isValid(), "a private fixture directory is required");
    QDir directory(root.path());
    check(directory.mkdir(QStringLiteral("component.pkg")), "component fixture directory");
    const auto distributionPath = directory.filePath(QStringLiteral("Distribution"));
    const auto componentPath = directory.filePath(QStringLiteral("component.pkg/PackageInfo"));
    const QByteArray distribution = R"XML(<?xml version="1.0"?><installer-gui-script>
      <options customize="never" require-scripts="false" hostArchitectures="arm64"/>
      <domains enable_anywhere="false" enable_currentUserHome="false" enable_localSystem="true"/>
      <volume-check><allowed-os-versions/></volume-check><pkg-ref id="test"/>
      </installer-gui-script>)XML";
    const QByteArray component = R"XML(<?xml version="1.0"?><pkg-info auth="root" install-location="/Applications"
      relocatable="false" postinstall-action="none" identifier="test" version="1.0.0"><payload/></pkg-info>)XML";
    write(distributionPath, distribution);
    write(componentPath, component);
    check(validateManagedPackageLayout(root.path()).isEmpty(), "script-free root package is accepted");

    auto changed = distribution;
    changed.replace("</installer-gui-script>", "<license file=\"License.rtf\"/></installer-gui-script>");
    write(distributionPath, changed);
    check(!validateManagedPackageLayout(root.path()).isEmpty(), "a license screen is never bypassed");
    changed = distribution;
    changed.replace("</installer-gui-script>", "<script>return true;</script></installer-gui-script>");
    write(distributionPath, changed);
    check(!validateManagedPackageLayout(root.path()).isEmpty(), "distribution scripts are rejected");
    changed = distribution;
    changed.replace("require-scripts=\"false\"", "require-scripts=\"true\"");
    write(distributionPath, changed);
    check(!validateManagedPackageLayout(root.path()).isEmpty(), "required scripts are rejected");
    changed = distribution;
    changed.replace("enable_currentUserHome=\"false\"", "enable_currentUserHome=\"true\"");
    write(distributionPath, changed);
    check(!validateManagedPackageLayout(root.path()).isEmpty(), "unexpected installation domains are rejected");
    changed = distribution;
    changed.replace("<pkg-ref id=\"test\"/>", "<pkg-ref id=\"test\" onConclusion=\"RequireRestart\"/>");
    write(distributionPath, changed);
    check(!validateManagedPackageLayout(root.path()).isEmpty(), "restart requirements are rejected");
    write(distributionPath, distribution);

    changed = component;
    changed.replace("<payload/>", "<scripts><postinstall file=\"postinstall\"/></scripts><payload/>");
    write(componentPath, changed);
    check(!validateManagedPackageLayout(root.path()).isEmpty(), "component scripts are rejected");
    changed = component;
    changed.replace("postinstall-action=\"none\"", "postinstall-action=\"restart\"");
    write(componentPath, changed);
    check(!validateManagedPackageLayout(root.path()).isEmpty(), "component restart is rejected");
    changed = component;
    changed.replace("install-location=\"/Applications\"", "install-location=\"/Library\"");
    write(componentPath, changed);
    check(!validateManagedPackageLayout(root.path()).isEmpty(), "unexpected destination is rejected");
    write(componentPath, component);
    const auto scriptsPath = directory.filePath(QStringLiteral("component.pkg/Scripts"));
    write(scriptsPath, "archive");
    check(!validateManagedPackageLayout(root.path()).isEmpty(), "script archives are rejected");
    check(QFile::remove(scriptsPath), "fixture script removal");
    const auto licensePath = directory.filePath(QStringLiteral("License.rtf"));
    write(licensePath, "license");
    check(!validateManagedPackageLayout(root.path()).isEmpty(), "license resources are rejected");
    check(QFile::remove(licensePath), "fixture license removal");
    const auto linkPath = directory.filePath(QStringLiteral("component.pkg/link"));
    check(QFile::link(componentPath, linkPath), "symbolic-link fixture creation");
    check(!validateManagedPackageLayout(root.path()).isEmpty(), "symbolic links are rejected");
    check(QFile::remove(linkPath), "fixture link removal");
    check(directory.mkdir(QStringLiteral("second.pkg")), "second component fixture directory");
    write(directory.filePath(QStringLiteral("second.pkg/PackageInfo")), component);
    check(!validateManagedPackageLayout(root.path()).isEmpty(), "extra components are rejected");

    const QByteArray payload = "./\n./Dreamscapes.app\n./._Dreamscapes.app\n./Dreamscapes.app/Contents/MacOS/Dreamscapes\n";
    check(validateManagedPayloadListing(payload, QStringLiteral("Dreamscapes")), "the selected bundle and its metadata are accepted");
    check(!validateManagedPayloadListing(payload + "./Other.app\n", QStringLiteral("Dreamscapes")), "another app is rejected");
    check(!validateManagedPayloadListing(payload + "./Dreamscapes.app/../../Library/file\n", QStringLiteral("Dreamscapes")), "traversal is rejected");
    check(!validateManagedPayloadListing(payload + "/Library/file\n", QStringLiteral("Dreamscapes")), "absolute paths are rejected");
    check(!validateManagedPayloadListing(payload + "./._Other.app\n", QStringLiteral("Dreamscapes")), "other top-level metadata is rejected");
    check(!validateManagedPayloadListing("./\n", QStringLiteral("Dreamscapes")), "an absent bundle is rejected");
}
