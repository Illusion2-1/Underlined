#include <translator/service.h>
#include "engine.h"
#include "core/log.h"
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QFile>
#include <QtConcurrentRun>
#include <algorithm>

namespace Bergamot {
namespace mt = marian::bergamot;

namespace {
// All published packs in models.json are intgemm.alphas models.
// Marian indexes both vocab names even when the contents are supplied in memory.
const char options[] = R"(
vocabs: [source.spm, target.spm]
beam-size: 1
max-length-break: 128
mini-batch-words: 256
max-length-factor: 2.0
skip-cost: true
cpu-threads: 0
quiet: true
quiet-translation: true
gemm-precision: int8shiftAlphaAll
)";

mt::MemoryBundle load(const Pack &pack)
{
    mt::MemoryBundle memory;
    for (const auto &part : pack.files) {
        QFile file(pack.directory + "/" + part.name);
        const bool model = part.name == "model";
        mt::AlignedMemory bytes(part.bytes, model ? 256 : 64);
        if (!file.open(QIODevice::ReadOnly) || file.size() != part.bytes ||
            file.read(bytes.begin(), part.bytes) != part.bytes ||
            QCryptographicHash::hash(QByteArrayView(bytes.begin(), part.bytes),
                                     QCryptographicHash::Sha256) != part.sha256)
            throw std::runtime_error("Invalid Bergamot file");
        if (model) {
            memory.models.push_back(std::move(bytes));
        } else if (part.name == "lex") {
            memory.shortlist = std::move(bytes);
        } else {
            auto vocab = std::make_shared<mt::AlignedMemory>(std::move(bytes));
            memory.vocabs.push_back(vocab);
            if (part.name == "vocab")
                memory.vocabs.push_back(vocab);
        }
    }
    return memory;
}
}

struct Engine::Decoder {
    QString directory;
    mt::Logger logger{mt::Logger::Config{}};
    std::unique_ptr<mt::TranslationModel> model;

    explicit Decoder(const Pack &pack) : directory(pack.directory)
    {
        marian::setThrowExceptionOnAbort(true);
        model = std::make_unique<mt::TranslationModel>(options, load(pack));
    }

    QString translate(const QString &text, const QPromise<LookupResult> &promise)
    {
        QString translated;
        std::optional<mt::TranslationCache> noCache;
        const auto complete = [&](mt::Response &&response) {
            translated = QString::fromStdString(response.target.text).trimmed();
        };
        // Only one selection can be queued in the decoder. On cancellation drain
        // its remaining batches without running inference or losing the model.
        auto request = model->makeRequest(0, text.toStdString(), complete, {}, noCache);
        model->enqueueRequest(request);
        mt::Batch batch;
        while (model->generateBatch(batch)) {
            if (!promise.isCanceled())
                model->translateBatch(0, batch);
        }
        return translated;
    }
};

Engine::Engine()
{
    // A single worker owns all Marian objects, including construction and teardown.
    worker.setMaxThreadCount(1);
    worker.setExpiryTimeout(-1);
}

Engine::~Engine()
{
    unload();
    worker.waitForDone();
}

void Engine::unload()
{
    if (started) {
        worker.start([this] {
            if (decoder) {
                decoder.reset();
                Log::write(Log::Debug, "offline.unloaded");
            }
        });
        started = false;
    }
}

QFuture<LookupResult> Engine::translate(const Pack &pack, const QString &text, const QList<TermMatch> &matches)
{
    started = true;
    return QtConcurrent::run(&worker, [this, pack, text, matches](QPromise<LookupResult> &promise) {
        try {
            if (!decoder || decoder->directory != pack.directory) {
                Log::write(Log::Debug, "offline.loading", {{"pair", pack.pair.id()}});
                QElapsedTimer timer;
                timer.start();
                decoder.reset();
                decoder = std::make_unique<Decoder>(pack);
                Log::write(Log::Debug, "offline.loaded", {{"pair", pack.pair.id()}, {"elapsed_ms", timer.elapsed()}});
            } else {
                Log::write(Log::Debug, "offline.model_reused", {{"pair", pack.pair.id()}});
            }
            if (promise.isCanceled())
                return;
            // Marian has no protected-span tool. Translate intervening runs on
            // the same worker, leaving punctuation and boundary spaces intact.
            QString translated;
            qsizetype offset = 0;
            const auto append = [&](qsizetype end) {
                const auto part = text.mid(offset, end - offset);
                const auto stripped = part.trimmed();
                if (std::none_of(part.cbegin(), part.cend(), [](QChar ch) { return ch.isLetterOrNumber(); })) {
                    translated += part;
                    return;
                }
                const auto start = part.indexOf(stripped);
                const auto result = decoder->translate(stripped, promise);
                if (result.isEmpty() && !promise.isCanceled())
                    throw std::runtime_error("Empty segment");
                translated += part.left(start) + result + part.mid(start + stripped.size());
            };
            for (const auto &match : matches) {
                if (promise.isCanceled())
                    return;
                append(match.offset);
                translated += match.rendering();
                offset = match.offset + match.source.size();
            }
            if (matches.isEmpty())
                translated = decoder->translate(text, promise);
            else if (!promise.isCanceled())
                append(text.size());
            if (promise.isCanceled())
                return;
            if (translated.isEmpty())
                promise.addResult(LookupResult(tl::make_unexpected(qtTrId("error.noText"))));
            else
                promise.addResult(LookupResult(LookupOutput{translated, {}}));
        } catch (const std::exception &) {
            Log::write(Log::Error, "offline.inference_failed",
                       {{"pair", pack.pair.id()}, {"stage", decoder ? "translate" : "load"}});
            decoder.reset();
            promise.addResult(LookupResult(tl::make_unexpected(qtTrId("offline.inferenceError"))));
        }
    });
}
}
