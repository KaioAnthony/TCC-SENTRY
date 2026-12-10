/**
 * SENTRY - Gestão de Usuários e Cartões RFID (Exclusivo Admin)
 */

let usersCache = [];
let cardsCache = [];

const CARD_STATUS_META = {
    ACTIVE: { label: 'Ativo', pillClass: 'status-active' },
    INACTIVE: { label: 'Inativo', pillClass: 'status-offline' },
    LOST: { label: 'Perdido', pillClass: 'status-warning' },
    REVOKED: { label: 'Revogado', pillClass: 'status-revoked' }
};

document.addEventListener('DOMContentLoaded', async () => {
    const user = await initAuth('ADMIN');
    if (!user) return;

    await Promise.all([loadUsers(), loadCards()]);

    // Filtros de Usuários
    document.getElementById('filter-user-search').addEventListener('input', debounce(loadUsers, 300));
    document.getElementById('filter-user-status').addEventListener('change', loadUsers);

    // Filtros de Cartões
    document.getElementById('filter-card-search').addEventListener('input', debounce(loadCards, 300));
    document.getElementById('filter-card-user').addEventListener('change', loadCards);
    document.getElementById('filter-card-status').addEventListener('change', loadCards);

    // Modal Usuário
    document.getElementById('btn-open-modal-user').addEventListener('click', () => openUserModal());
    document.getElementById('form-user').addEventListener('submit', handleSaveUser);

    // Modal Cartão
    document.getElementById('btn-open-modal-card').addEventListener('click', () => openCardModal());
    document.getElementById('btn-open-modal-card-top').addEventListener('click', () => openCardModal());
    document.getElementById('form-card').addEventListener('submit', handleSaveCard);
});

function switchTab(tab) {
    const isCards = tab === 'cards';
    document.getElementById('tab-btn-users').classList.toggle('active', !isCards);
    document.getElementById('tab-btn-cards').classList.toggle('active', isCards);
    document.getElementById('panel-users').style.display = isCards ? 'none' : 'block';
    document.getElementById('panel-cards').style.display = isCards ? 'block' : 'none';

    if (isCards) {
        loadCards();
    }
}

async function loadUsers() {
    const search = document.getElementById('filter-user-search').value.trim();
    const status = document.getElementById('filter-user-status').value;

    try {
        let endpoint = '/users?';
        if (search) endpoint += `search=${encodeURIComponent(search)}&`;
        if (status) endpoint += `status=${encodeURIComponent(status)}&`;

        const response = await apiFetch(endpoint);
        const users = response?.data?.users || [];

        if (!search && !status) {
            usersCache = users;
            populateUserSelects(usersCache);
        } else if (usersCache.length === 0) {
            const allRes = await apiFetch('/users');
            usersCache = allRes?.data?.users || users;
            populateUserSelects(usersCache);
        }

        renderUsersTable(users);
    } catch (err) {
        showToast(`Erro ao carregar usuários: ${err.message}`, 'danger');
    }
}

function populateUserSelects(users) {
    const filterSelect = document.getElementById('filter-card-user');
    const modalSelect = document.getElementById('card-user-id');

    const prevFilterVal = filterSelect.value;
    const prevModalVal = modalSelect.value;

    const optionsHtml = users.map(u =>
        `<option value="${u.id}">${escapeHtml(u.name)} (${escapeHtml(u.email)})</option>`
    ).join('');

    filterSelect.innerHTML = `<option value="">Todos os usuários</option>${optionsHtml}`;
    modalSelect.innerHTML = `<option value="">Selecione um usuário...</option>${optionsHtml}`;

    if (prevFilterVal) filterSelect.value = prevFilterVal;
    if (prevModalVal) modalSelect.value = prevModalVal;
}

function renderUsersTable(users) {
    const tbody = document.getElementById('tbody-users');
    if (!users || users.length === 0) {
        tbody.innerHTML = `<tr><td colspan="8" style="text-align: center; padding: 24px; color: var(--text-muted);">Nenhum usuário encontrado.</td></tr>`;
        return;
    }

    tbody.innerHTML = users.map(u => {
        const statusClass = u.status === 'ACTIVE' ? 'status-active' : 'status-inactive';
        const statusText = u.status === 'ACTIVE' ? 'Ativo' : 'Inativo';
        const toggleLabel = u.status === 'ACTIVE' ? 'Desativar' : 'Ativar';
        const toggleClass = u.status === 'ACTIVE' ? 'btn-danger' : 'btn-secondary';

        return `
            <tr>
                <td>
                    <div style="font-weight: 600; color: #fff;">${escapeHtml(u.name)}</div>
                    <div style="font-size: 0.75rem; color: var(--text-muted);">Criado em ${formatDate(u.created_at)}</div>
                </td>
                <td>${escapeHtml(u.email)}</td>
                <td>
                    <span class="code-badge" style="color: ${u.role_name === 'ADMIN' ? 'var(--primary)' : 'var(--text-secondary)'};">
                        ${escapeHtml(u.role_name)}
                    </span>
                </td>
                <td>${escapeHtml(u.job_title || 'N/A')}</td>
                <td><span class="code-badge">${escapeHtml(u.institutional_id || 'N/A')}</span></td>
                <td>
                    <span style="font-weight: 700; color: ${u.active_cards_count > 0 ? 'var(--success)' : 'var(--text-muted)'};">
                        ${u.active_cards_count} ativo(s)
                    </span>
                </td>
                <td>
                    <span class="status-pill ${statusClass}">
                        ${statusText}
                    </span>
                </td>
                <td style="text-align: right; white-space: nowrap;">
                    <button class="btn btn-secondary btn-sm" onclick="openUserCardsTab(${u.id})" title="Gerenciar Cartões deste Usuário">
                        Cartões
                    </button>
                    <button class="btn btn-secondary btn-sm" onclick="openCardModal(null, ${u.id})" title="Associar Novo Cartão RFID">
                        + Cartão
                    </button>
                    <button class="btn btn-secondary btn-sm" onclick="openUserModalById(${u.id})" title="Editar Usuário">
                        Editar
                    </button>
                    <button class="btn ${toggleClass} btn-sm" onclick="toggleUserStatus(${u.id})" title="${toggleLabel} Conta">
                        ${toggleLabel}
                    </button>
                </td>
            </tr>
        `;
    }).join('');
}

function openUserModalById(userId) {
    const user = usersCache.find(u => Number(u.id) === Number(userId));
    openUserModal(user || null);
}

function openUserCardsTab(userId) {
    document.getElementById('filter-card-search').value = '';
    document.getElementById('filter-card-status').value = '';
    document.getElementById('filter-card-user').value = String(userId);
    switchTab('cards');
}

function openUserModal(user = null) {
    const modal = document.getElementById('modal-user');
    const title = document.getElementById('modal-user-title');
    const form = document.getElementById('form-user');
    const passHint = document.getElementById('password-hint');
    const passInput = document.getElementById('user-password');

    form.reset();

    if (user) {
        title.textContent = 'Editar Usuário';
        document.getElementById('user-id').value = user.id;
        document.getElementById('user-name').value = user.name;
        document.getElementById('user-email').value = user.email;
        document.getElementById('user-role').value = user.role_id;
        document.getElementById('user-job').value = user.job_title || '';
        document.getElementById('user-inst-id').value = user.institutional_id || '';
        passInput.required = false;
        passHint.style.display = 'block';
    } else {
        title.textContent = 'Cadastrar Novo Usuário';
        document.getElementById('user-id').value = '';
        passInput.required = true;
        passHint.style.display = 'none';
    }

    modal.classList.add('open');
}

function closeUserModal() {
    document.getElementById('modal-user').classList.remove('open');
}

async function handleSaveUser(e) {
    e.preventDefault();
    const id = document.getElementById('user-id').value;
    const name = document.getElementById('user-name').value.trim();
    const email = document.getElementById('user-email').value.trim();
    const role_id = document.getElementById('user-role').value;
    const job_title = document.getElementById('user-job').value.trim();
    const institutional_id = document.getElementById('user-inst-id').value.trim();
    const password = document.getElementById('user-password').value;

    const payload = { role_id, name, email, job_title, institutional_id };
    if (password) payload.password = password;

    try {
        if (id) {
            await apiFetch(`/users/${id}`, { method: 'PUT', body: payload });
            showToast('Usuário atualizado com sucesso!', 'success');
        } else {
            await apiFetch('/users', { method: 'POST', body: payload });
            showToast('Usuário cadastrado com sucesso!', 'success');
        }
        closeUserModal();
        await Promise.all([loadUsers(), loadCards()]);
    } catch (err) {
        showToast(err.message, 'danger');
    }
}

async function toggleUserStatus(id) {
    if (!confirm('Deseja realmente alterar a situação cadastral desta conta?')) return;
    try {
        const response = await apiFetch(`/users/${id}/status`, { method: 'PATCH' });
        showToast(response.message, 'success');
        loadUsers();
    } catch (err) {
        showToast(err.message, 'danger');
    }
}

// ─── GESTÃO DE CARTÕES RFID (EXCLUSIVO ADMIN) ───────────────────────────────

async function loadCards() {
    const search = document.getElementById('filter-card-search').value.trim();
    const userId = document.getElementById('filter-card-user').value;
    const status = document.getElementById('filter-card-status').value;

    try {
        let endpoint = '/cards?';
        if (search) endpoint += `search=${encodeURIComponent(search)}&`;
        if (userId) endpoint += `user_id=${encodeURIComponent(userId)}&`;
        if (status) endpoint += `status=${encodeURIComponent(status)}&`;

        const response = await apiFetch(endpoint);
        const cards = response?.data?.cards || [];
        cardsCache = cards;

        if (!search && !userId && !status) {
            document.getElementById('cards-total-badge').textContent = String(cards.length);
        } else {
            const allRes = await apiFetch('/cards');
            const total = allRes?.data?.cards?.length ?? cards.length;
            document.getElementById('cards-total-badge').textContent = String(total);
        }

        renderCardsTable(cards);
    } catch (err) {
        showToast(`Erro ao carregar cartões RFID: ${err.message}`, 'danger');
    }
}

function renderCardsTable(cards) {
    const tbody = document.getElementById('tbody-cards');
    if (!cards || cards.length === 0) {
        tbody.innerHTML = `<tr><td colspan="6" style="text-align: center; padding: 24px; color: var(--text-muted);">Nenhum cartão RFID encontrado.</td></tr>`;
        return;
    }

    tbody.innerHTML = cards.map(c => {
        const meta = CARD_STATUS_META[c.status] || { label: c.status || 'Desconhecido', pillClass: 'status-offline' };
        const ownerName = c.user_name || 'Usuário não encontrado';
        const ownerEmail = c.user_email || '';

        return `
            <tr>
                <td>
                    <span class="code-badge">${escapeHtml(c.rfid_uid)}</span>
                </td>
                <td>
                    <span style="color: #fff; font-weight: 500;">${escapeHtml(c.label || 'Sem rótulo')}</span>
                </td>
                <td>
                    <div style="font-weight: 600; color: #fff;">${escapeHtml(ownerName)}</div>
                    ${ownerEmail ? `<div style="font-size: 0.75rem; color: var(--text-muted);">${escapeHtml(ownerEmail)}</div>` : ''}
                </td>
                <td>
                    <span class="status-pill ${meta.pillClass}">
                        ${escapeHtml(meta.label)}
                    </span>
                </td>
                <td>${formatDate(c.issued_at || c.created_at)}</td>
                <td style="text-align: right; white-space: nowrap;">
                    <button class="btn btn-secondary btn-sm" onclick="openCardModal(${c.id})" title="Editar Cartão RFID">
                        Editar
                    </button>
                    <button class="btn btn-danger btn-sm" onclick="deleteCard(${c.id})" title="Excluir Cartão RFID">
                        Excluir
                    </button>
                </td>
            </tr>
        `;
    }).join('');
}

function openCardModal(cardId = null, preselectedUserId = null) {
    const modal = document.getElementById('modal-card');
    const title = document.getElementById('modal-card-title');
    const submitBtn = document.getElementById('btn-save-card');
    const form = document.getElementById('form-card');

    form.reset();
    populateUserSelects(usersCache);

    if (cardId) {
        const card = cardsCache.find(c => Number(c.id) === Number(cardId));
        if (!card) {
            showToast('Cartão não encontrado para edição.', 'danger');
            return;
        }
        title.textContent = 'Editar Cartão RFID';
        submitBtn.textContent = 'Salvar Alterações';
        document.getElementById('card-id').value = card.id;
        document.getElementById('card-user-id').value = String(card.user_id || '');
        document.getElementById('card-uid').value = card.rfid_uid || '';
        document.getElementById('card-label').value = card.label || '';
        document.getElementById('card-status').value = card.status || 'ACTIVE';
    } else {
        title.textContent = 'Associar Cartão RFID';
        submitBtn.textContent = 'Cadastrar Cartão';
        document.getElementById('card-id').value = '';
        document.getElementById('card-status').value = 'ACTIVE';
        if (preselectedUserId) {
            document.getElementById('card-user-id').value = String(preselectedUserId);
        } else {
            const filteredUser = document.getElementById('filter-card-user').value;
            if (filteredUser) {
                document.getElementById('card-user-id').value = filteredUser;
            }
        }
    }

    modal.classList.add('open');
}

function closeCardModal() {
    document.getElementById('modal-card').classList.remove('open');
}

async function handleSaveCard(e) {
    e.preventDefault();
    const id = document.getElementById('card-id').value;
    const user_id = document.getElementById('card-user-id').value;
    const rfid_uid = document.getElementById('card-uid').value.trim().toUpperCase();
    const label = document.getElementById('card-label').value.trim();
    const status = document.getElementById('card-status').value;

    const payload = { user_id: Number(user_id), rfid_uid, label, status };

    try {
        if (id) {
            await apiFetch(`/cards/${id}`, {
                method: 'PUT',
                body: payload
            });
            showToast('Cartão RFID atualizado com sucesso!', 'success');
        } else {
            await apiFetch('/cards', {
                method: 'POST',
                body: payload
            });
            showToast('Cartão RFID associado com sucesso!', 'success');
        }
        closeCardModal();
        await Promise.all([loadCards(), loadUsers()]);
    } catch (err) {
        showToast(err.message, 'danger');
    }
}

async function deleteCard(cardId) {
    const card = cardsCache.find(c => Number(c.id) === Number(cardId));
    const cardInfo = card ? `${card.rfid_uid} (${card.user_name || 'Sem usuário'})` : `#${cardId}`;
    if (!confirm(`Deseja realmente excluir o cartão RFID ${cardInfo}? Esta ação não pode ser desfeita.`)) {
        return;
    }

    try {
        await apiFetch(`/cards/${cardId}`, { method: 'DELETE' });
        showToast('Cartão RFID excluído com sucesso!', 'success');
        await Promise.all([loadCards(), loadUsers()]);
    } catch (err) {
        showToast(err.message, 'danger');
    }
}

function debounce(func, wait) {
    let timeout;
    return function (...args) {
        clearTimeout(timeout);
        timeout = setTimeout(() => func.apply(this, args), wait);
    };
}
