// 화면 설정(즐겨찾기 등)을 브라우저 localStorage에 둔다. 값은 문자열 배열이다.
window.tmPrefs = {
    load(name) {
        try {
            const value = JSON.parse(localStorage.getItem("testmanager." + name) || "[]");
            return Array.isArray(value) ? value : [];
        } catch {
            return [];
        }
    },

    save(name, values) {
        localStorage.setItem("testmanager." + name, JSON.stringify(values));
    },
};

// 탐색기 도우미. 이름 바꾸기 입력칸을 열면 글자를 모두 고른다.
window.tmUi = {
    selectAll(element) {
        element.focus();
        element.select();
    },

    // 비교 표를 마크다운으로 복사한다(127.0.0.1은 보안 컨텍스트라 클립보드 API를 쓸 수 있다).
    copyText(text) {
        return navigator.clipboard.writeText(text);
    },
};

// Firefox는 dataTransfer에 값이 없으면 끌기를 시작하지 않는다. Blazor 끌어 놓기가 모든 브라우저에서 동작하게 빈 값을 넣는다.
document.addEventListener("dragstart", (event) => {
    if (event.dataTransfer) {
        event.dataTransfer.setData("text/plain", "");
        event.dataTransfer.effectAllowed = "move";
    }
});
