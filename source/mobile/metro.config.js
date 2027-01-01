// Learn more: https://docs.expo.dev/guides/customizing-metro
const { getDefaultConfig } = require('expo/metro-config');

const config = getDefaultConfig(__dirname);

// The web app packs (scripts/pack-web.js) are assets: they ship in builds
// and in EAS Updates like an image would.
config.resolver.assetExts.push('glyphpack');

module.exports = config;
