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

            host.insertAdjacentHTML('beforeend', `
              <fieldset disabled>
                <legend><button>Options</button></legend>
                <button role="switch" aria-checked="false">Alerts</button>
              </fieldset>`);
            const group = host.lastElementChild;
            const [options, alerts] = group.querySelectorAll('button');
            await Promise.resolve();
            const alertsId = alerts.dataset.gpuiId;
            check(!state(options).disabled && state(alerts).disabled && !alerts.disabled,
                  'Button state missed inherited disabling or the first legend exception');
            check(alertsId === 'refresh-activate-switch-1' && alerts.dataset.gpuiComponent === 'switch'
                  && state(alerts).checked === false, 'Button lost explicit role or checked state');
            group.disabled = false;
            await Promise.resolve();
            check(state(alerts).disabled === false, 'Observer missed enabled fieldset');
            group.disabled = true;
            await Promise.resolve();
            check(!state(options).disabled && state(alerts).disabled, 'Observer missed disabled fieldset');
            group.disabled = false;
            binding.refreshSubtree(group);
            check(state(alerts).disabled === false, 'Subtree refresh missed enabled button');
            alerts.focus();
            alerts.setAttribute('aria-disabled', 'true');
            alerts.setAttribute('aria-checked', 'true');
            options.setAttribute('aria-pressed', 'mixed');
            await Promise.resolve();
            check(state(alerts).disabled && state(alerts).checked && state(options).pressed === 'mixed',
                  'Observer missed button ARIA changes');
            alerts.removeAttribute('aria-disabled');
            options.removeAttribute('aria-pressed');
            delete alerts.dataset.gpuiId;
            binding.refresh();
            check(!state(alerts).disabled && !('pressed' in state(options)),
                  'Full refresh retained removed ARIA state');
            check(document.activeElement === alerts && alerts.dataset.gpuiId === alertsId,
                  'Full refresh lost button focus or identity');
        } finally {
            binding.destroy();
            host.remove();
        }
    }""")
