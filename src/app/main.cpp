#include "core/config/ConfigRepository.h"
#include "core/storage/AppPaths.h"
#include "ui/Flow.h"

#include <QApplication>
#include <QFontDatabase>
#include <QIcon>
#include <QLocale>
#include <QSettings>
#include <QTranslator>

int main(int argc, char *argv[]) {
  QApplication a(argc, argv);
  a.setWindowIcon(QIcon(":/images/icons/logo.ico"));

  QFontDatabase::addApplicationFont(
      ":/fonts/fonts/Roboto-VariableFont_wdth,wght.ttf");
  QFontDatabase::addApplicationFont(
      ":/fonts/fonts/Roboto-Italic-VariableFont_wdth,wght.ttf");

  QFont globalFont("Roboto", 10);
  globalFont.setFeature("tnum", 1);
  a.setFont(globalFont);

  QSettings settings("NaxStudio", "Flow");
  const QString dataDir = AppPaths::resolveDataDir(&settings);

  bool loadedFromDisk = false;
  const AppConfig startupConfig =
      ConfigRepository::load(dataDir, nullptr, &loadedFromDisk);
  const QString locale = ConfigRepository::resolveStartupLocale(
      startupConfig, loadedFromDisk, &settings);

  QLocale::setDefault(QLocale(locale));

  QTranslator translator;
  if (translator.load(":/lang/" + locale + ".qm")) {
    a.installTranslator(&translator);
  }

  Flow w;
  switch (startupConfig.general.startupMode) {
  case StartupWindowMode::FullScreen:
    w.showFullScreen();
    break;
  case StartupWindowMode::Normal:
    w.show();
    break;
  case StartupWindowMode::Maximized:
  default:
    w.showMaximized();
    break;
  }

  return a.exec();
}
