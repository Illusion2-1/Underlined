#include "desktop/credentialstore.h"
#include <QProcess>
#include <QStandardPaths>

namespace {
class SecretService final : public CredentialStore
{
public:
    std::optional<QByteArray> read() const override
    {
        return run({"lookup"}, {});
    }

    bool write(const QByteArray &data) const override
    {
        const QStringList operation = data.isEmpty() ? QStringList{"clear"}
            : QStringList{"store", "--label=Underlined API keys"};
        return run(operation, data).has_value();
    }

private:
    static std::optional<QByteArray> run(QStringList args, const QByteArray &input)
    {
        // Use the system libsecret client. Never put a secret in argv or a shell command.
        const auto tool = QStandardPaths::findExecutable("secret-tool", {"/usr/bin", "/bin", "/usr/local/bin"});
        if (tool.isEmpty())
            return std::nullopt;
        args << "application" << "io.underlined.Underlined" << "account" << "api-keys";
        QProcess process;
        process.start(tool, args);
        if (!process.waitForStarted(3000))
            return std::nullopt;
        if (!input.isEmpty())
            process.write(input);
        process.closeWriteChannel();
        if (!process.waitForFinished(30000)) {
            process.kill();
            process.waitForFinished();
            return std::nullopt;
        }
        if (process.exitStatus() != QProcess::NormalExit)
            return std::nullopt;
        if (process.exitCode() == 0)
            return process.readAllStandardOutput();
        // libsecret exits with 1 and no diagnostic on a lookup without a match.
        if (args.first() == "lookup" && process.exitCode() == 1 && process.readAllStandardError().isEmpty())
            return QByteArray{};
        return std::nullopt;
    }
};
}

std::shared_ptr<CredentialStore> CredentialStore::system()
{
    return std::make_shared<SecretService>();
}
