// Hasła zaszyfrowanych dysków i token Home Assistant w pęku kluczy (Secret Service: gnome-keyring, KWallet). Ten sam zapis co w GNOME.
#pragma once
#include <QString>
namespace Secrets {
QString diskPass(const QString &uuid, bool ask);                                     // ask: wolno pokazać okno odblokowania pęku
bool hasDiskPass(const QString &uuid);
bool saveDiskPass(const QString &uuid, const QString &label, const QString &pass);
void forgetDiskPass(const QString &uuid);
bool available();
QString token(const QString &url);                                                     // token Home Assistant dla tego adresu; nigdy nie pokazuje okien
bool saveToken(const QString &url, const QString &token);
void forgetToken(const QString &url);
}
