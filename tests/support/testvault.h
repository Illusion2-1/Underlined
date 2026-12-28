#pragma once

#include "core/ports/credentialstore.h"

class TestVault final : public CredentialStore
{
public:
    mutable std::optional<QByteArray> data = QByteArray{};
    mutable int reads = 0;
    mutable int writes = 0;
    bool locked = false;

    std::optional<QByteArray> read() const override { ++reads; return data; }
    bool write(const QByteArray &bytes) const override
    {
        ++writes;
        if (locked)
            return false;
        data = bytes;
        return true;
    }
};
