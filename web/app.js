// Shared browser helpers for the C++ HTTP API.
const API_BASE = "/api";

async function api(path, options = {}) {
    const headers = { "Content-Type": "application/json", ...(options.headers || {}) };
    const token = sessionStorage.getItem("authToken");
    if (token) headers.Authorization = "Bearer " + token;

    const response = await fetch(API_BASE + path, { ...options, headers });
    const body = await response.json().catch(() => ({}));
    if (!response.ok) {
        const error = new Error(body.error || "The request could not be completed.");
        error.status = response.status;
        throw error;
    }
    return body;
}

function saveSession(token, voter) {
    sessionStorage.setItem("authToken", token);
    sessionStorage.setItem("voter", JSON.stringify(voter));
}

function clearSession() {
    sessionStorage.removeItem("authToken");
    sessionStorage.removeItem("voter");
}
