// Injury_Engine: TargetMenu "torture" panel for SkyrimNet_SexLab (an extension panel; see SkyrimNet_SexLab
// docs/reference/extension-panels.md). Ships as an MO2 overlay at PrismaUI/views/SkyrimNet_SexLab/panels/; the option
// SKSE/Plugins/SkyrimNet_SexLab/webui/TargetMenu/Actor/options/0800_injury_engine_torture.json names it.
// [Start] initiator / torturer / torture method / hits / tortured: the initiator has the torturer torture the tortured
// with the method (Injury_Engine_Actions.TM_StartTorture). hits: 3 or 9 strikes (ends by itself) or 12+ (sent as
// "many": until stopped). When the torturer is already torturing (or the
// menu's actor is being tortured) the method list gains "stop", selected by default (TM_StopTorture).
// Status: papyrusQuery('Injury_Engine_Actions', 'TortureStatus', formId) ->
//   "<methods csv>|<role>|<torturer formId>|<victim formId>|<method>|<busy>", role "torturer" | "tortured" | "" (any
//   case: Papyrus string interning; parseStatus lowercases); busy = "<formId>:torturing,<formId>:tortured,..." for
//   every running torture. Busy actors are listed greyed out where BeginTorture would refuse them: a tortured actor
//   as torturer ("(being tortured)"), a torturing actor as tortured ("(torturing)").
//   Every method is listed; "!name[:reason]" = the torturer can't use it now, shown greyed out with the reason and
//   not selectable. Reasons: slave (Diary of Mine slave without weapon permission: whip, slap), whip (no padded whip
//   while "NPC must already carry a whip" is on), dom (no Diary of Mine: slap), spell (no Flames / Frostbite / Sparks).
//   No reason (older .pex): the method's NEEDS text.
//   7th field: the torturer's Diary of Mine weapon permission, "allowed" | "forbidden" | "" (not a DOM slave).
// [Allow weapons] / [Disallow weapons] (beside the method pulldown, DOM slaves only; Disallow not while torturing):
//   papyrusQuery('Injury_Engine_Actions', 'AllowWeapons' | 'ForbidWeapons', torturer) sets the torturer's Diary of
//   Mine "Hold weapons" permission and answers with its new status (same format as TortureStatus).
// Uses SexLab view globals: registerTargetPanel, createPulldownCascade, firePapyrusOption,
// renderPapyrusPanel, eligibleParamActors, outfitFindActor, formIdU32, tmActorParam, hidePanel, papyrusQuery,
// targetActor, playerActor, papyrusSelectedOpt.
(function () {
    const BASE_METHODS = ['whip', 'slap', 'punch', 'fire', 'frost', 'shock'];
    // Why a method is greyed out (label suffix): the status reason first, else the method's NEEDS text.
    const REASONS = {
        slave: 'DOM slave: no weapon permission',
        whip: 'needs a padded whip',
        dom: 'needs Diary of Mine'
    };
    const NEEDS = {
        whip: 'needs a padded whip',
        slap: 'needs Diary of Mine',
        fire: 'needs Flames',
        frost: 'needs Frostbite',
        shock: 'needs Sparks'
    };
    // Hits pulldown: value goes to TM_StartTorture (StrikesOfHits); "many" = until stopped.
    const HITS = [
        { label: '3', value: '3' },
        { label: '9', value: '9' },
        { label: '12+', value: 'many' }
    ];
    let tUi = {
        initiator: 0,
        torturer: 0,
        tortured: 0,
        method: 'punch',
        hits: 'many',
        methods: BASE_METHODS.slice(),
        disabled: new Set(),  // methods the torturer can't use now
        reasons: new Map(),   // disabled method -> reason key from the status
        dom: '',              // torturer's Diary of Mine weapon permission: 'allowed' | 'forbidden' | ''
        busy: new Map(),      // formId -> 'torturing' | 'tortured' (every running torture)
        torturing: false,     // the chosen torturer has a running torture
        pendingFid: 0,        // actor whose status is being queried (nothing is defaulted meanwhile)
        menuActor: 0          // the actor the TargetMenu was opened on
    };

    function firstEnabled() {
        return tUi.methods.find(m => m !== 'stop' && !tUi.disabled.has(m)) || 'punch';
    }

    function playerFid() {
        return formIdU32(playerActor && playerActor.formId);
    }

    function isOpen() {
        return papyrusSelectedOpt && papyrusSelectedOpt.panel === 'torture';
    }

    // "<methods>|<role>|<torturer>|<victim>|<method>|<busy>" -> object (null when the query failed).
    // Every word is lowercased: Papyrus interns strings case-insensitively, so the role and method names come back
    // in whatever case another literal in the script used first (2026-11-29: "Torturer" and "Fire" made the panel
    // miss a running torture, so the menu's actor was not the torturer and "stop" was missing).
    function parseStatus(value) {
        if (value === null || value === undefined)
            return null;
        const parts = String(value).split('|');
        const raw = (parts[0] || '').split(',').map(s => s.trim().toLowerCase()).filter(Boolean);
        // "!name:reason": greyed out, with the reason key after the colon (optional)
        const disabled = new Set();
        const reasons = new Map();
        const methods = raw.map(s => {
            if (!s.startsWith('!')) return s;
            const [name, reason] = s.slice(1).split(':');
            disabled.add(name);
            if (reason) reasons.set(name, reason);
            return name;
        });
        return {
            methods: methods.length ? methods : BASE_METHODS.slice(),
            disabled: disabled,
            reasons: reasons,
            role: (parts[1] || '').trim().toLowerCase(),
            torturer: formIdU32(parts[2] || 0),
            victim: formIdU32(parts[3] || 0),
            method: (parts[4] || '').trim().toLowerCase(),
            busy: parseBusy(parts[5]),
            dom: (parts[6] || '').trim().toLowerCase()  // 'allowed' | 'forbidden' | '' (DOM slave weapon permission)
        };
    }

    // "<formId>:torturing,<formId>:tortured" -> Map(formId -> role)
    function parseBusy(text) {
        const busy = new Map();
        String(text || '').split(',').forEach((entry) => {
            const pair = entry.split(':');
            const fid = formIdU32(pair[0] || 0);
            const role = (pair[1] || '').trim().toLowerCase();
            if (fid && (role === 'torturing' || role === 'tortured')) busy.set(fid, role);
        });
        return busy;
    }

    function noteBusy(st) {
        if (st && st.busy) tUi.busy = st.busy;
    }

    // Why an actor can't take this role now ('' = it can): BeginTorture refuses a tortured torturer and a torturing
    // victim. A torturer who is torturing stays selectable (a restart / stop). role undefined: never busy.
    function busyReason(fid, role) {
        const state = tUi.busy.get(formIdU32(fid));
        if (role === 'torturer' && state === 'tortured') return 'being tortured';
        if (role === 'tortured' && state === 'torturing') return 'torturing';
        return '';
    }

    // Applies a status for the chosen torturer: its methods, plus "stop" (selected) while it is torturing. A torturing
    // torturer keeps its running pair: tortured = its victim, so picking a method switches the method on that victim
    // (2026-12-12: the menu opened on Coralyn kept Coralyn as tortured; switching Sven from punch to whip moved him off
    // Nina onto Coralyn). keepTortured (weapons button only): the tortured stays as picked. (2026-12-12 earlier: the
    // menu on Coralyn defaulted Nina, who was torturing Sven, as torturer and offered "stop" without selecting it.)
    function applyTorturerStatus(st, keepTortured) {
        tUi.torturing = !!st && st.role === 'torturer';
        tUi.methods = st ? st.methods.slice() : BASE_METHODS.slice();
        tUi.disabled = st && st.disabled ? new Set(st.disabled) : new Set();
        tUi.reasons = st && st.reasons ? new Map(st.reasons) : new Map();
        tUi.dom = st && st.dom ? st.dom : '';
        if (tUi.torturing) tUi.methods.unshift('stop');
        if (tUi.torturing) {
            tUi.method = 'stop';
            if (st.victim && !keepTortured) tUi.tortured = st.victim;
        } else if (!tUi.methods.includes(tUi.method) || tUi.disabled.has(tUi.method) || tUi.method === 'stop') {
            tUi.method = firstEnabled();
        }
    }

    // No running torture around the menu's actor: it is the tortured; the torturer is the last one when still around
    // (and not the menu's actor or the player), else the first other NPC.
    function choosePlainPair() {
        const pool = eligibleParamActors();
        const pfid = playerFid();
        const target = formIdU32(tUi.menuActor);
        const cur = formIdU32(tUi.torturer);
        if (!cur || !outfitFindActor(pool, cur) || cur === target || cur === pfid || busyReason(cur, 'torturer')) {
            const pick = pool.find(a => formIdU32(a.formId) !== pfid && formIdU32(a.formId) !== target
                && !busyReason(a.formId, 'torturer')) || null;
            tUi.torturer = pick ? formIdU32(pick.formId) : 0;
        }
        if (target && target !== formIdU32(tUi.torturer)) tUi.tortured = target;
    }

    function queryTorturer(fid, keepTortured) {
        fid = formIdU32(fid);
        tUi.pendingFid = 0;
        tUi.torturing = false;
        if (!fid || typeof papyrusQuery !== 'function') {
            applyTorturerStatus(null);
            return;
        }
        tUi.pendingFid = fid;
        papyrusQuery('Injury_Engine_Actions', 'TortureStatus', fid).then((value) => {
            if (formIdU32(tUi.pendingFid) !== fid)
                return; // a newer pick
            tUi.pendingFid = 0;
            const st = parseStatus(value);
            noteBusy(st);
            if (formIdU32(tUi.torturer) === fid)
                applyTorturerStatus(st, keepTortured);
            if (isOpen()) renderPapyrusPanel();
        });
    }

    // The menu's actor: torturing -> it is the torturer (stop); tortured -> its torturer (stop); else the victim.
    // No target (or the player): TortureStatus answers with the running torture nearest the player, as role
    // "torturer" with that pair (2026-11-28: the panel opened with no target showed a guessed pair while Nia was
    // torturing Coralyn).
    function queryTarget(fid) {
        fid = formIdU32(fid) || playerFid();
        if (!fid || typeof papyrusQuery !== 'function') {
            tUi.pendingFid = 0;
            choosePlainPair();
            queryTorturer(tUi.torturer, false);
            return;
        }
        tUi.pendingFid = fid;
        papyrusQuery('Injury_Engine_Actions', 'TortureStatus', fid).then((value) => {
            if (formIdU32(tUi.pendingFid) !== fid)
                return;
            tUi.pendingFid = 0;
            const st = parseStatus(value);
            noteBusy(st);
            if (st && st.role === 'torturer') {
                tUi.torturer = st.torturer || fid;
                applyTorturerStatus(st);
            } else if (st && st.role === 'tortured' && st.torturer) {
                tUi.torturer = st.torturer;
                tUi.tortured = fid;
                applyTorturerStatus({ methods: st.methods, disabled: st.disabled, reasons: st.reasons, dom: st.dom, role: 'torturer', torturer: st.torturer, victim: fid, method: st.method });
            } else {
                choosePlainPair();
                queryTorturer(tUi.torturer, false);
                if (isOpen()) renderPapyrusPanel();
                return;
            }
            if (isOpen()) renderPapyrusPanel();
        });
    }

    function canStart() {
        if (tUi.pendingFid) return false;
        if (!tUi.initiator || !tUi.torturer) return false;
        if (formIdU32(tUi.torturer) === playerFid()) return false;
        if (tUi.method === 'stop') return true;
        if (tUi.disabled.has(tUi.method)) return false;
        if (busyReason(tUi.torturer, 'torturer') || busyReason(tUi.tortured, 'tortured')) return false;
        return !!tUi.tortured && formIdU32(tUi.tortured) !== formIdU32(tUi.torturer);
    }

    function fireStart(opt) {
        if (!canStart()) return;
        const initiator = tmActorParam(tUi.initiator);
        const torturer = tmActorParam(tUi.torturer);
        if (tUi.method === 'stop') {
            firePapyrusOption(opt, {
                executionFunctionName: 'TM_StopTorture',
                parameterMapping: [
                    { type: 'speaker', name: 'initiator' },
                    { type: 'speaker', name: 'torturer' }
                ],
                initiator: initiator,
                torturer: torturer,
                closeWebUI: true
            });
        } else {
            firePapyrusOption(opt, {
                executionFunctionName: 'TM_StartTorture',
                parameterMapping: [
                    { type: 'speaker', name: 'initiator' },
                    { type: 'speaker', name: 'torturer' },
                    { type: 'target', name: 'tortured' },
                    { type: 'dynamic', name: 'method' },
                    { type: 'dynamic', name: 'hits' }
                ],
                initiator: initiator,
                torturer: torturer,
                tortured: tmActorParam(tUi.tortured),
                method: tUi.method,
                hits: tUi.hits,
                closeWebUI: true
            });
        }
        if (typeof hidePanel === 'function') {
            hidePanel('target_menu_panel');
            hidePanel('control_panel');
        }
    }

    // role 'torturer' / 'tortured': actors busyReason refuses are listed greyed out and can't be picked (SexLab's
    // cascade skips disabled leaves); the initiator pulldown passes no role.
    function actorCascade(key, caption, pool, currentFid, onPick, role) {
        const cur = formIdU32(currentFid);
        const hit = cur ? pool.find(a => formIdU32(a.formId) === cur) : null;
        return createPulldownCascade({
            key: key,
            caption: caption,
            display: hit ? hit.label : '—',
            tree: pool.map(a => {
                const reason = busyReason(a.formId, role);
                return {
                    label: reason ? a.label + ' (' + reason + ')' : a.label,
                    value: formIdU32(a.formId),
                    current: formIdU32(a.formId) === cur,
                    disabled: !!reason
                };
            }),
            onPick: (node) => {
                if (busyReason(node.value, role)) return;
                onPick(node.value);
            }
        }, pool.length === 0);
    }

    // Method pulldown: methods the torturer can't use are listed greyed out (SexLab's cascade skips disabled leaves).
    function methodLabel(m) {
        if (!tUi.disabled.has(m)) return m;
        return m + ' (' + (REASONS[tUi.reasons.get(m)] || NEEDS[m] || 'unavailable') + ')';
    }

    function methodCascade() {
        return createPulldownCascade({
            key: 'torture_method_pulldown',
            caption: 'method',
            display: tUi.method,
            tree: tUi.methods.map(m => ({
                label: methodLabel(m),
                value: m,
                current: m === tUi.method,
                disabled: tUi.disabled.has(m)
            })),
            onPick: (node) => {
                if (tUi.disabled.has(node.value)) return;
                tUi.method = node.value;
                renderPapyrusPanel();
            }
        }, false);
    }

    // True when whip or slap is greyed out only because the torturer is a Diary of Mine slave without DOM's
    // "Hold weapons" permission (reason "slave"): the Allow button can lift that.
    function slaveBlocked() {
        return tUi.reasons.get('whip') === 'slave' || tUi.reasons.get('slap') === 'slave';
    }

    // The DOM permission button beside the method pulldown: "Allow weapons" while whip / slap are blocked by it,
    // "Disallow weapons" for a DOM slave that has it (not while it is torturing: DOM would strip the weapon mid-torture;
    // ForbidWeapons refuses then too). null = no button.
    function domButton() {
        if (slaveBlocked() || tUi.dom === 'forbidden')
            return weaponsButton('Allow weapons', 'AllowWeapons', 'Diary of Mine: let the torturer hold weapons (whip, slap)');
        if (tUi.dom === 'allowed' && !tUi.torturing)
            return weaponsButton('Disallow weapons', 'ForbidWeapons', 'Diary of Mine: the torturer may no longer hold weapons (no whip, no slap)');
        return null;
    }

    // Injury_Engine_Actions.AllowWeapons / ForbidWeapons set the torturer's DOM "Hold weapons" permission (as DOM's
    // own MCM toggle does) and answer with its new TortureStatus, so whip and slap become selectable or greyed out.
    function weaponsButton(label, fn, tip) {
        const btn = document.createElement('div');
        btn.className = 'action-btn';
        btn.textContent = label;
        btn.title = tip;
        btn.onclick = () => {
            const fid = formIdU32(tUi.torturer);
            if (!fid || tUi.pendingFid || typeof papyrusQuery !== 'function') return;
            tUi.pendingFid = fid;
            renderPapyrusPanel();
            papyrusQuery('Injury_Engine_Actions', fn, fid).then((value) => {
                if (formIdU32(tUi.pendingFid) !== fid)
                    return; // a newer pick
                tUi.pendingFid = 0;
                const st = parseStatus(value);
                noteBusy(st);
                if (formIdU32(tUi.torturer) === fid)
                    applyTorturerStatus(st, true);
                if (isOpen()) renderPapyrusPanel();
            });
        };
        return btn;
    }

    function hitsLabel(v) {
        const h = HITS.find(x => x.value === v);
        return h ? h.label : '12+';
    }

    function hitsCascade() {
        return createPulldownCascade({
            key: 'torture_hits_pulldown',
            caption: 'hits',
            display: hitsLabel(tUi.hits),
            tree: HITS.map(h => ({
                label: h.label,
                value: h.value,
                current: h.value === tUi.hits
            })),
            onPick: (node) => {
                tUi.hits = node.value;
                renderPapyrusPanel();
            }
        }, false);
    }

    function render(body, opt) {
        const pool = eligibleParamActors();
        const pfid = playerFid();
        const torturerPool = pool.filter(a => formIdU32(a.formId) !== pfid);

        if (!outfitFindActor(pool, tUi.initiator))
            tUi.initiator = pfid || (pool[0] ? formIdU32(pool[0].formId) : 0);
        if (!outfitFindActor(torturerPool, tUi.torturer) && !tUi.pendingFid) {
            const pick = torturerPool.find(a => formIdU32(a.formId) !== formIdU32(tUi.tortured)
                && !busyReason(a.formId, 'torturer')) || null;
            tUi.torturer = pick ? formIdU32(pick.formId) : 0;
            if (tUi.torturer) queryTorturer(tUi.torturer, false);
        }
        const torturedPool = pool.filter(a => formIdU32(a.formId) !== formIdU32(tUi.torturer));
        if (!tUi.pendingFid && !outfitFindActor(torturedPool, tUi.tortured)) {
            // never the player by default: the menu's actor, else the first other NPC
            const menu = outfitFindActor(torturedPool, tUi.menuActor) && !busyReason(tUi.menuActor, 'tortured')
                ? formIdU32(tUi.menuActor) : 0;
            const npc = torturedPool.find(a => formIdU32(a.formId) !== pfid && !busyReason(a.formId, 'tortured'))
                || torturedPool[0] || null;
            tUi.tortured = menu || (npc ? formIdU32(npc.formId) : 0);
        }

        const bar = document.createElement('div');
        bar.className = 'bottom-bar top-bar';
        const startBtn = document.createElement('div');
        startBtn.className = 'action-btn start_button';
        startBtn.textContent = tUi.method === 'stop' ? 'Stop' : 'Start';
        if (!canStart()) startBtn.classList.add('disabled');
        startBtn.onclick = () => {
            if (startBtn.classList.contains('disabled')) return;
            fireStart(opt);
        };
        bar.appendChild(startBtn);
        body.appendChild(bar);

        const fields = document.createElement('div');
        fields.className = 'labeled-fields';
        const addField = (labelText, node) => {
            const field = document.createElement('div');
            field.className = 'dyn-field';
            const lab = document.createElement('label');
            lab.textContent = labelText || ' ';
            field.appendChild(lab);
            if (node) field.appendChild(node);
            fields.appendChild(field);
        };

        addField('initiator', actorCascade('initiator_pulldown', 'initiator', pool, tUi.initiator, (fid) => {
            tUi.initiator = fid;
            renderPapyrusPanel();
        }));
        const waiting = () => {
            const wait = document.createElement('span');
            wait.textContent = '…';
            return wait;
        };
        addField('torturer', tUi.pendingFid && !tUi.torturer ? waiting() : actorCascade('torturer_pulldown', 'torturer', torturerPool, tUi.torturer, (fid) => {
            const previous = formIdU32(tUi.torturer);
            tUi.torturer = fid;
            if (formIdU32(tUi.tortured) === formIdU32(fid)) {
                // keep a pair: the menu's actor, else the torturer just replaced
                tUi.tortured = formIdU32(tUi.menuActor) !== formIdU32(fid) ? tUi.menuActor : previous;
            }
            queryTorturer(fid, false);
            renderPapyrusPanel();
        }, 'torturer'));
        if (tUi.pendingFid) {
            const wait = document.createElement('span');
            wait.textContent = '…';
            addField('method', wait);
        } else {
            const domBtn = domButton();
            if (domBtn) {
                const row = document.createElement('div');
                row.style.display = 'flex';
                row.style.alignItems = 'center';
                row.style.gap = '6px';
                row.appendChild(methodCascade());
                row.appendChild(domBtn);
                addField('method', row);
            } else {
                addField('method', methodCascade());
            }
        }
        if (tUi.method !== 'stop' && !tUi.pendingFid) addField('hits', hitsCascade());
        if (tUi.method !== 'stop') {
            addField('tortured', actorCascade('tortured_pulldown', 'tortured', torturedPool, tUi.tortured, (fid) => {
                tUi.tortured = fid;
                renderPapyrusPanel();
            }, 'tortured'));
        }
        body.appendChild(fields);
    }

    // The menu's actor decides the defaults once TortureStatus answers (queryTarget): torturing -> it and its victim;
    // tortured -> its torturer and it; neither -> it is the tortured (choosePlainPair). Nothing is picked before the
    // answer, so a running pair is never replaced by a guess (2026-11-28: Coralyn shown as torturer and the player as
    // tortured while Nia was torturing Coralyn).
    function onOpen(opt) {
        const pfid = playerFid();
        const target = formIdU32(targetActor && targetActor.formId);
        tUi.menuActor = target;
        tUi.initiator = pfid || target;
        tUi.tortured = target;
        tUi.method = tUi.methods.includes(tUi.method) && tUi.method !== 'stop' && !tUi.disabled.has(tUi.method)
            ? tUi.method : firstEnabled();
        if (formIdU32(tUi.torturer) === target) tUi.torturer = 0; // shown as "…" until the answer
        queryTarget(target);
    }

    registerTargetPanel('torture', {
        render: render,
        onOpen: onOpen,
        skipHeader: true
    });
})();
