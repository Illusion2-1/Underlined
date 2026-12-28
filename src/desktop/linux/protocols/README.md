Wayland client bindings are generated locally with `wayland-scanner`. The XML files
carry their original licenses.

- [ext-data-control-v1](https://gitlab.freedesktop.org/wayland/wayland-protocols/-/blob/main/staging/ext-data-control/ext-data-control-v1.xml)
- [wlr-layer-shell-unstable-v1](https://github.com/swaywm/wlr-protocols/blob/master/unstable/wlr-layer-shell-unstable-v1.xml)
  has two local edits. The C++ keyword `namespace` was renamed and the unused
  `get_popup` opcode is reserved without parameters to avoid linking another
  copy of xdg-shell. Never call this reserved request.
