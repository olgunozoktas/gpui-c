"""Exercise synchronous control refresh and subsequent observer delivery."""


def check_agent_refresh(page):
    page.evaluate("""async () => {
        const {connectControls} = await import('./agent.js');
        const host = document.createElement('div');
        host.dataset.gpuiScope = 'refresh';
        host.dataset.gpuiComponent = 'panel';
        host.innerHTML = `
          <section data-gpui-scope="left" data-gpui-component="panel">
            <input type="checkbox">
          </section>
          <section><button>Save</button><input type="checkbox"></section>`;
        document.body.append(host);
        const [left, right] = host.children;
        const field = left.firstElementChild;
        const [save, other] = right.children;
        const state = el => JSON.parse(el.dataset.gpuiState);
        function check(ok, message) {
            if (!ok) throw new Error(message);
        }
        function checkRoot(el) {
            check(el.dataset.gpuiId === el.dataset.gpuiScope && el.dataset.gpuiPart === 'root',
                  'Missing root metadata for ' + el.dataset.gpuiScope);
        }
        let binding = connectControls(host);
        try {
            checkRoot(host);
            checkRoot(left);
            const id = field.dataset.gpuiId;
            field.checked = other.checked = true;
            save.disabled = true;
            const added = document.createElement('button');
            right.append(added);
            left.insertAdjacentHTML('beforeend', `
              <div data-gpui-scope="nested" data-gpui-component="panel">
                <button aria-pressed="true">Pin</button>
              </div>`);
            const nested = left.lastElementChild;
            binding.refreshSubtree(left);
            checkRoot(nested);
            check(state(field).checked && state(nested.firstElementChild).pressed,
                  'Partial refresh missed a descendant');
            // A silent property change outside the subtree must stay unpublished.
            check(!state(other).checked, 'Partial refresh visited a sibling');
            await Promise.resolve();
            check(state(save).disabled && added.dataset.gpuiId && !state(added).disabled,
                  'Partial refresh lost pending sibling mutations');

            field.checked = false;
            save.disabled = false;
            binding.refresh();
            check(!state(field).checked && state(other).checked && !state(save).disabled,
                  'Full refresh missed live state');
            // Mutate again before yielding, including an already refreshed control.
            save.disabled = true;
            field.disabled = true;
            const late = document.createElement('button');
            host.append(late);
            await Promise.resolve();
            check(state(save).disabled && state(field).disabled && late.dataset.gpuiId,
                  'Observer missed changes after refresh');
            check(id && field.dataset.gpuiId === id, 'Refresh changed control identity');

            // A later control can synchronously mutate a field already visited.
            const read = other.getAttribute;
            other.getAttribute = function(name) {
                if (name === "aria-busy") field.disabled = false;
                return read.call(this, name);
            };
            binding.refresh();
            delete other.getAttribute;
            check(!field.disabled && state(field).disabled, 'Expected change during scan');
            await Promise.resolve();
            check(!state(field).disabled, 'Refresh discarded a change raised during the scan');
            field.disabled = true;
            binding.refresh();

            const stale = binding;
            stale.destroy();
            field.checked = true;
            stale.refreshSubtree(field);
            stale.refresh();
            check(!state(field).checked, 'Destroyed binding published state');
            binding = connectControls(host);
            check(state(field).checked, 'Rebind missed live state');
            field.checked = false;
            stale.refreshSubtree(field);
            stale.refresh();
            stale.destroy();
            check(state(field).checked, 'Old binding published after rebind');
            binding.refreshSubtree(field);
            check(!state(field).checked, 'Replacement binding missed the target itself');
            field.disabled = false;
            await Promise.resolve();
            check(!state(field).disabled, 'Stale destroy disconnected replacement observer');
        } finally {
            binding.destroy();
            host.remove();
        }
    }""")
