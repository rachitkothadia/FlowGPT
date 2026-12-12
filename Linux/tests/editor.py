"""Disposable GTK target for the Linux accessibility insertion check."""
import os
from pathlib import Path
import gi
gi.require_version("Gtk", "3.0")
from gi.repository import Gtk

window = Gtk.Window(title="FlowGPT test editor")
entry = Gtk.Entry()
entry.set_text("Before  after")
window.add(entry)
window.connect("destroy", Gtk.main_quit)
entry.connect("changed", lambda _: Path(os.environ["FLOWGPT_EDITOR_VALUE"]).write_text(entry.get_text()))
window.show_all()
window.present()
entry.grab_focus()
entry.set_position(7)
Gtk.main()
