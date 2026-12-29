#include "androidinput.h"
#include <QCoreApplication>
#include <QJniArray>
#include <QJniEnvironment>
#include <QJniObject>
#include <utility>

namespace {
using Android = QNativeInterface::QAndroidApplication;

// Qt and the Activity have different event loops. Only touch the receiver on Qt's thread.
template<class Callback>
void deliver(Callback callback)
{
    QMetaObject::invokeMethod(qApp, [callback] {
        if (auto *input = qApp->findChild<AndroidInput *>())
            callback(input);
    }, Qt::QueuedConnection);
}

void receivedInput(JNIEnv *, jclass, jstring text, jint token, jstring preview, jboolean external)
{
    deliver([value = QJniObject(text).toString(), token, url = QJniObject(preview).toString(), external]
            (AndroidInput *input) {
        emit input->received(value, token, url, external);
    });
}

void receivedLink(JNIEnv *, jclass, jstring link)
{
    deliver([value = QJniObject(link).toString()](AndroidInput *input) {
        emit input->importLink(value);
    });
}

void documentPicked(JNIEnv *, jclass, jboolean saving, jstring uri)
{
    const QUrl file(QJniObject(uri).toString(), QUrl::StrictMode);
    deliver([saving, file](AndroidInput *input) {
        // Only pass through document-provider grants, never arbitrary file paths.
        emit input->glossaryDocument(saving, file.scheme() == "content" ? file : QUrl{});
    });
}

void inputFailed(JNIEnv *, jclass, jboolean camera)
{
    deliver([camera](AndroidInput *input) {
        emit input->problem(camera ? qtTrId("mobile.cameraError") : qtTrId("error.image"));
    });
}
}

bool AndroidInput::attach()
{
    setParent(qApp);
    const auto complete = +[](JNIEnv *, jclass, jlong id, jstring text, jbyteArray jpeg) {
        auto bytes = jpeg ? QJniArray<jbyte>(jpeg).toContainer() : QByteArray{};
        deliver([id = quint64(id), value = QJniObject(text).toString(), bytes](AndroidInput *input) {
            if (input->activeRequest != id)
                return;
            input->activeRequest = 0;
            if (!bytes.isEmpty())
                emit input->imageReady(id, bytes);
            else if (!value.trimmed().isEmpty()) {
                emit input->recognized(value);
                emit input->finished(id, value);
            } else
                emit input->finished(id, tl::make_unexpected(
                    input->sendingImage ? qtTrId("error.image") : qtTrId("mobile.noText")));
        });
    };
    if (!QJniEnvironment().registerNativeMethods("io/underlined/app/MainActivity", {
            {"receivedInput", "(Ljava/lang/String;ILjava/lang/String;Z)V", reinterpret_cast<void *>(receivedInput)},
            {"receivedLink", "(Ljava/lang/String;)V", reinterpret_cast<void *>(receivedLink)},
            {"documentPicked", "(ZLjava/lang/String;)V", reinterpret_cast<void *>(documentPicked)},
            {"inputFailed", "(Z)V", reinterpret_cast<void *>(inputFailed)},
            {"complete", "(JLjava/lang/String;[B)V", reinterpret_cast<void *>(complete)}})) {
        emit problem(qtTrId("error.reader"));
        return false;
    }
    return Android::context().callMethod<jboolean>("attach");
}

void AndroidInput::pick(bool camera)
{
    Android::context().callMethod<void>("pick", jboolean(camera));
}

void AndroidInput::pickGlossary(const QUrl &suggestion)
{
    Android::context().callMethod<void>("pickGlossary", suggestion.fileName());
}

void AndroidInput::clearImage()
{
    Android::context().callMethod<void>("clearImage");
}

void AndroidInput::returnToSource()
{
    Android::context().callMethod<void>("returnToSource");
}

void AndroidInput::translate(const QString &text)
{
    selection = text;
    emit requested(CaptureMode::Text);
}

void AndroidInput::crop(int token, QRectF area, bool direct)
{
    imageToken = token;
    region = area.normalized().intersected({0, 0, 1, 1});
    emit requested(direct ? CaptureMode::Image : CaptureMode::Ocr);
}

void AndroidInput::start(quint64 id, CaptureMode mode, const QString &languages)
{
    emit reading(id, {});
    if (mode == CaptureMode::Text)
        return emit finished(id, std::exchange(selection, {}));
    if (region.isEmpty())
        return emit finished(id, tl::make_unexpected(qtTrId("error.area")));
    activeRequest = id;
    sendingImage = mode == CaptureMode::Image;
    Android::context().callMethod<void>("process", jlong(id), jint(imageToken),
        jfloat(region.left()), jfloat(region.top()), jfloat(region.right()), jfloat(region.bottom()),
        jboolean(sendingImage), languages);
}
