const fs = require("fs");
const path = require("path");
const zlib = require("zlib");

class GzipReplacePlugin {
  constructor({ dir = "build/js" } = {}) {
    this.dir = dir;
  }

  apply(compiler) {
    compiler.hooks.afterEmit.tapAsync(
      "GzipReplacePlugin",
      (compilation, callback) => {
        const jsDir = path.resolve(compiler.options.output.path, "js");
        fs.readdir(jsDir, (err, files) => {
          if (err) return callback(err);
          const jsFiles = files.filter((f) => f.endsWith(".js"));
          let pending = jsFiles.length;
          if (!pending) return callback();
          jsFiles.forEach((file) => {
            const filePath = path.join(jsDir, file);
            fs.readFile(filePath, (err, data) => {
              if (err) return callback(err);
              zlib.gzip(data, (err, gzipped) => {
                if (err) return callback(err);
                fs.writeFile(filePath, gzipped, (err) => {
                  if (err) return callback(err);
                  if (!--pending) callback();
                });
              });
            });
          });
        });
      }
    );
  }
}

module.exports = GzipReplacePlugin;
