"""Verify the reviewed UI kit file set. Update only after reviewing a change."""
from pathlib import Path
import hashlib
import json
import sys

import theme_tokens

KIT = Path(__file__).resolve().parents[1] / 'ui-kit'
LOCK = KIT.parent / 'deps/ui-kit.sha256.json'
PUBLIC = ('LICENSE', 'account.css', 'account.js', 'agent.js', 'app-shell.css', 'app-shell.js', 'choices.css', 'choices.js', 'combobox.css', 'combobox.js', 'directory.css', 'directory.js', 'documents.css', 'documents.js', 'fields.js', 'code-edit.js', 'otp-input.js', 'otp-input.css', 'inbox.css', 'inbox.js', 'invitations.css', 'invitations.js', 'kit.css', 'kit.js', 'layout.css', 'media.js', 'navigation.js', 'overlays.css', 'overlays.js', 'period.css', 'period.js', 'projects.css', 'projects.js', 'scales.css', 'scales.js', 'scale-base.js', 'range-slider.js', 'rating.js', 'settings.css', 'settings.js', 'shell.css', 'shell.js', 'steps.css', 'steps.js', 'tasks.css', 'tasks.js', 'workspace.css', 'workspace.js')
SITE_FILES = PUBLIC + ("demo.js", "README.md")
FILES = PUBLIC + ('package.json', 'README.md', 'layout.html', 'demo.js')


def verify(update=False):
    if {f.name for f in KIT.iterdir()} != set(FILES) or any(
        p.is_symlink() or not p.is_file() for p in KIT.iterdir()
    ):
        raise ValueError('Unexpected UI kit files')
    theme_tokens.check()
    package = json.loads((KIT / 'package.json').read_text())
    allowed = {'name', 'version', 'type', 'license', 'exports', 'files'}
    if set(package) != allowed or sorted(package['files']) != sorted(PUBLIC):
        raise ValueError('UI kit must contain only approved files and no lifecycle scripts or dependencies')
    exports = {"./" + name: "./" + name for name in PUBLIC if name.endswith((".js", ".css"))}
    if package["exports"] != {".": "./kit.js", **exports}:
        raise ValueError("UI kit exports must match the reviewed modules")
    hashes = {name:hashlib.sha256((KIT / name).read_bytes()).hexdigest() for name in FILES}
    if update:
        LOCK.write_text(json.dumps(hashes, indent=2, sort_keys=True) + '\n')
    if hashes != json.loads(LOCK.read_text()):
        raise ValueError('UI kit content changed. Review the changes before updating the lock.')
    return hashes


if __name__ == '__main__':
    verify(sys.argv[1:] == ['--update'])
