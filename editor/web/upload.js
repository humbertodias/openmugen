// SPDX-License-Identifier: MIT

// The editor's web build: a folder the user chooses, copied into the page's files under /upload (replacing the last
// one), keeping its files' paths in it. Then the editor is told (om_folder_chosen, in web_files.cpp).
addToLibrary({
  om_choose_folder__deps: ['$FS'],
  om_choose_folder: function () {
    const input = document.createElement('input');
    input.type = 'file';
    input.webkitdirectory = true;
    input.multiple = true;
    input.onchange = async function () {
      const remove = function (path) {
        for (const name of FS.readdir(path)) {
          if (name === '.' || name === '..') continue;
          const inner = path + '/' + name;
          if (FS.isDir(FS.stat(inner).mode)) {
            remove(inner);
            FS.rmdir(inner);
          } else {
            FS.unlink(inner);
          }
        }
      };
      try { FS.mkdir('/upload'); } catch (e) {}
      remove('/upload');
      for (const file of input.files) {
        const path = '/upload/' + file.webkitRelativePath;
        let folder = '';
        for (const part of path.split('/').slice(1, -1)) {
          folder += '/' + part;
          try { FS.mkdir(folder); } catch (e) {}
        }
        FS.writeFile(path, new Uint8Array(await file.arrayBuffer()));
      }
      _om_folder_chosen();
    };
    input.click();
  },
});
