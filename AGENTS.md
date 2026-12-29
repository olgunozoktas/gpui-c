# GPUI-C component contract

Every new browser component must work through the agent surface by default.
Define its stable component ID, unique scene, typed properties, defaults,
labels and available actions in docs/catalog.json. Give each interactive
control a unique, persistent C accessibility ID and its actual role, label,
value, disabled and selection state. Never encode user content into IDs.
Implement property getters alongside setters. Keep editable content, secrets
and credentials out of the public state. Keep read-only parts non-actionable.

Run `python3 scripts/component_contract.py` after catalog changes. Never edit
the generated section by hand. Package both WASM variants and run docs_verify.
Test the rendered state and actions through scripts/test_component_previews.py
and scripts/test_ui_kit.py. Check keyboard access and focus retention, reset,
remount, both themes, mobile and desktop. Record benchmark changes with
their workloads and limitations. The optional ui-kit package may depend on
the public host API. The runtime must remain usable without ui-kit.
