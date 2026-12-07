const { merge } = require('webpack-merge');
const common = require('./webpack.common.js');
const HtmlWebpackPlugin = require('html-webpack-plugin');
const CopyPlugin = require('copy-webpack-plugin');

module.exports = merge(common, {
  mode: 'production',
  plugins: [
    new HtmlWebpackPlugin({
      template: './index.html',
      // The template loads the app after jQuery; avoid initializing it twice.
      inject: false,
    }),
    new CopyPlugin({
      patterns: [
        { from: 'faces', to: 'faces' },
        { from: 'img', to: 'img' },
        { from: 'css', to: 'css' },
        { from: 'svgs', to: 'svgs' },
        { from: 'janine', to: 'janine' },
        { from: 'games', to: 'games' },
        { from: 'games/melon', to: 'games/melon' },
        { from: 'games/melon/assets', to: 'games/melon/assets' },
        { from: 'downloads', to: 'downloads' },
        { from: '.htaccess', to: '.htaccess', toType: 'file' },
        { from: '.well-known', to: '.well-known' },
        { from: 'cha-ching', to: 'cha-ching' },
        { from: 'js/vendor', to: 'js/vendor' },
        { from: 'icon.svg', to: 'icon.svg' },
        { from: 'favicon.ico', to: 'favicon.ico' },
        { from: 'robots.txt', to: 'robots.txt' },
        { from: 'icon.png', to: 'icon.png' },
        { from: '404.html', to: '404.html' },
        { from: 'FaceTracker.css', to: 'FaceTracker.css' },
        { from: 'face-tracker.js', to: 'face-tracker.js' },
        { from: 'site.webmanifest', to: 'site.webmanifest' },
      ],
    }),
  ],
});
