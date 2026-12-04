if (typeof process !== 'undefined' && process.versions && process.versions.node) {
  if (!Module['stdin']) {
    var tau_stdin_fs = require('fs');
    var tau_stdin_buf = Buffer.alloc(4096);
    var tau_stdin_pos = 0;
    var tau_stdin_len = 0;
    var tau_stdin_eof = false;
    // what a read waits on while a non-blocking stdin has no data yet
    var tau_stdin_pause = new Int32Array(new SharedArrayBuffer(4));
    Module['stdin'] = function () {
      if (tau_stdin_eof) {
        return null;
      }
      while (tau_stdin_pos >= tau_stdin_len) {
        try {
          tau_stdin_len = tau_stdin_fs.readSync(0, tau_stdin_buf, 0, tau_stdin_buf.length, null);
          tau_stdin_pos = 0;
        } catch (e) {
          if (e.code === 'EOF') {
            tau_stdin_eof = true;
            return null;
          }
          if (e.code === 'EAGAIN') {
            // 10 ms, so the wait does not spin
            Atomics.wait(tau_stdin_pause, 0, 0, 10);
            continue;
          }
          throw e;
        }
        if (tau_stdin_len === 0) {
          tau_stdin_eof = true;
          return null;
        }
      }
      return tau_stdin_buf[tau_stdin_pos++];
    };
  }

  // Full-root host filesystem mirror, matching the parser's node host
  // (external/parser/js/tau-wasm-terminal/node.js): a host "/x" is reachable
  // at "/host/x", and relative paths resolve against the caller's cwd. A wasm
  // module has no other way to open a host file.
  //
  // This leaves the batch stdin contract above untouched: readSync still
  // returns null only on real EOF, a NUL byte is still a data byte, and
  // EAGAIN still waits and tries again.
  var tau_host_fs = require('fs');
  // On Windows the root "/" of NODEFS is the root of the drive of the
  // working directory, so a path on that drive takes its POSIX form there
  // (C:\a\b is /a/b). A path on another drive stays as given.
  var tau_drive = process.platform === 'win32'
    ? process.cwd().slice(0, 2).toUpperCase() : '';
  var tau_posix_path = function (path) {
    if (tau_drive && /^[A-Za-z]:[\\/]/.test(path)
        && path.slice(0, 2).toUpperCase() === tau_drive)
      return path.slice(2).replace(/\\/g, '/');
    return path;
  };
  // An absolute argument names a host path whether it exists or not (an
  // output path does not exist yet), so it is reached through /host.
  var tau_host_arg = function (arg) {
    if (!arg) return arg;
    var path = tau_posix_path(arg);
    return (path.charAt(0) === '/' && path !== '/host'
        && path.indexOf('/host/') !== 0) ? '/host' + path : arg;
  };
  Module['arguments'] = (Module['arguments'] || process.argv.slice(2))
    .map(tau_host_arg);
  for (var tau_argv = 2; tau_argv < process.argv.length; ++tau_argv)
    process.argv[tau_argv] = tau_host_arg(process.argv[tau_argv]);
  Module['preRun'] = (Module['preRun'] || []).slice();
  Module['preRun'].push(function () {
    FS.mkdir('/host');
    FS.mount(NODEFS, { root: '/' }, '/host');
    FS.chdir('/host' + tau_posix_path(process.cwd()));

    // Transparent full-root fallback. A spec string can carry an absolute host
    // path (e.g. `in file("/home/.../x.in")`) that the VFS does not hold. On a
    // failed lookup whose directory is absent from the VFS, retry the path
    // under /host, which NODEFS mirrors. A path whose directory IS in the VFS
    // (e.g. /tmp) keeps resolving in the VFS, so the mount cannot shadow it.
    var tau_lookup_path = FS.lookupPath;
    // '/host'+path when the path is absolute, outside /host, its directory is
    // absent from the VFS, and that directory exists on the host; else null.
    var tau_host_fallback = function (path) {
      if (typeof path !== 'string' || path.charAt(0) !== '/'
          || path.indexOf('/host/') === 0)
        return null;
      var tau_dir = path.substring(0, path.lastIndexOf('/')) || '/';
      try {
        tau_lookup_path.call(FS, tau_dir, { follow: true });
      } catch (e) {
        // tau_dir is the original host path; a mapped /host+dir does not
        // exist on the host filesystem.
        if (tau_host_fs.existsSync(tau_dir))
          return '/host' + path;
      }
      return null;
    };
    FS.lookupPath = function (path, opts) {
      try {
        // FS.open passes noent_okay, so a missing path yields a result with no
        // node instead of throwing; handle both the result and the throw.
        var result = tau_lookup_path.call(FS, path, opts);
        if (result && result.node) return result;
        var mapped = tau_host_fallback(path);
        return mapped ? tau_lookup_path.call(FS, mapped, opts) : result;
      } catch (e) {
        var mapped = tau_host_fallback(path);
        if (mapped) return tau_lookup_path.call(FS, mapped, opts);
        throw e;
      }
    };
  });
}
