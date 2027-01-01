// app.json holds the configuration; this only adds what depends on the
// machine that builds.
//
// Push notifications from a server (Firebase console campaigns, Expo push)
// need the app's Firebase file on Android. It is not in the repository: an
// EAS environment variable of type file named GOOGLE_SERVICES_JSON provides
// it to cloud builds, or a google-services.json next to this file to local
// ones. Without it the app builds and works as before, with only its own
// (Bluetooth) notifications.
const fs = require('fs');
const path = require('path');

module.exports = ({ config }) => {
  const local = path.join(__dirname, 'google-services.json');
  const file = process.env.GOOGLE_SERVICES_JSON || (fs.existsSync(local) ? './google-services.json' : null);
  if (file) config.android = { ...config.android, googleServicesFile: file };
  return config;
};
