document.getElementById('authForm').addEventListener('submit', async (e) => {
    e.preventDefault();

    const formData = new FormData(e.target);
    const email = formData.get('email')?.toString().trim();
    const password = formData.get('password')?.toString();

    // Валидация на клиенте
    if (!email || !password) {
        document.getElementById('result').innerText = 'Пожалуйста, заполните все поля';
        return;
    }

    // Простая валидация email
    const emailRegex = /^[^\s@]+@[^\s@]+\.[^\s@]+$/;
    if (!emailRegex.test(email)) {
        document.getElementById('result').innerText = 'Некорректный формат email';
        return;
    }

    try {
        const response = await fetch('http://localhost:50501/api/v1/auth/login', {
            method: 'POST',
            headers: {
                'Content-Type': 'application/json'
            },
            body: JSON.stringify({
                requestType: "authRequest",
                email: email,
                password: password
            })
        });

        const result = await response.json();

        if (response.ok && result.token) {
            // Успешная аутентификация
            localStorage.setItem('authToken', result.token);
            window.location.href = '../main_page/main.html';
        } else {
            // Ошибка от сервера
            const errorMsg = result.error || 'Ошибка аутентификации';
            document.getElementById('result').innerText = errorMsg;
        }

    } catch (err) {
        console.error('Authentication error:', err);
        // Более дружелюбное сообщение для пользователя
        if (err.name === 'TypeError' && err.message.includes('fetch')) {
            document.getElementById('result').innerText = 'Не удалось подключиться к серверу';
        } else {
            document.getElementById('result').innerText = 'Произошла ошибка при входе';
        }
    }
});