"""Generate and validate the default browser agent contract."""
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]


def contracts(components):
    result = {}
    ids, routes = set(), set()
    for component in components:
        cid, route = component['id'], component['route']
        if not re.fullmatch('[a-z][a-z0-9-]*', cid) or cid in ids or route in routes:
            raise ValueError(f"Invalid or duplicate component ID or route for {cid}")
        ids.add(cid)
        routes.add(route)
        if not component['browser_capable']:
            continue
        scene = component['scene_id']
        if type(scene) is not int or scene in result:
            raise ValueError(f"Invalid or duplicate scene for {cid}")
        props = component['props']
        actions = component.get('actions', [])
        for items in (props, actions):
            if any(type(i['id']) is not int or not 0 <= i['id'] <= 0xffffffff for i in items):
                raise ValueError(f"Expected uint32 contract ID for {cid}")
            if len({i['id'] for i in items}) != len(items) or any(not i['label'] for i in items):
                raise ValueError(f"Missing label or duplicate contract ID for {cid}")
        if len({p['key'] for p in props}) != len(props) or any(
            p['kind'] not in ('i32', 'f32') or not re.fullmatch('[a-z][a-z0-9_-]*', p['key']) for p in props
        ):
            raise ValueError(f"Invalid property for {cid}")
        result[scene] = dict(id=cid, name=component['name'], props=props, actions=actions)
        if 'batchActions' in component:
            if cid != 'accordion' or scene != 107 or component['batchActions'] != ['activateMany']:
                raise ValueError(f"Unsupported batch action for {cid}")
            result[scene]['batchActions'] = component['batchActions']
        if 'nodeActions' in component:
            roles = component['nodeActions']
            if not isinstance(roles, dict) or not all(
                re.fullmatch('[a-z]+', role) and isinstance(names, list) and
                all(isinstance(name, str) and re.fullmatch('[a-z][a-zA-Z]*', name) for name in names)
                and len(set(names)) == len(names) for role, names in roles.items()
            ):
                raise ValueError(f"Invalid node actions for {cid}")
            result[scene]['nodeActions'] = roles
    source = (ROOT / 'wasm/gpui_wasm_exports.c').read_text()
    scenes = re.findall(r'^#define COMP_\w+\s+(\d+)U', source, re.M)
    if sorted(map(int, scenes)) != sorted(result):
        raise ValueError("Every COMP_ scene must have exactly one browser catalog entry")
    return result


def generated(source, components):
    start = source.index('// BEGIN component catalog')
    end = source.index('// END component catalog', start)
    lines = ['// BEGIN component catalog (scripts/component_contract.py)', 'const COMPONENTS = {']
    for scene, definition in contracts(components).items():
        lines.append(f'  {scene}: {json.dumps(definition, separators=(",", ":"))},')
    return source[:start] + '\n'.join(lines) + '\n};\n' + source[end:]


if __name__ == '__main__':
    js = ROOT / 'wasm/gpui-c.js'
    js.write_text(generated(js.read_text(), json.loads((ROOT / 'docs/catalog.json').read_text())['components']))
