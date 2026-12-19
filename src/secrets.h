// Hasła zaszyfrowanych dysków w pęku kluczy (Secret Service: gnome-keyring, KWallet). Ten sam zapis co w GNOME.
#pragma once
#include <QString>
namespace Secrets {
QString diskPass(const QString &uuid, bool ask);                                     // ask: wolno pokazać okno odblokowania pęku
bool hasDiskPass(const QString &uuid);
bool saveDiskPass(const QString &uuid, const QString &label, const QString &pass);
void forgetDiskPass(const QString &uuid);
bool available();
}
