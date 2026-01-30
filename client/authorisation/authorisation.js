document.getElementById('authForm').addEventListener('submit', async (e) => {
    e.preventDefault();

    const formData = new FormData(e.target);
    const email = formData.get('email');
    const password = formData.get('password');

    try {
        const response = await fetch('http://localhost:50501/api/v1/auth/login', {
            method: 'POST',
            headers: {
                'Content-Type': 'application/json',
                'Accept': 'application/json'
            },
            body: JSON.stringify({
                requestType: "authRequest",
                email: email,
                password: password
            })
        });

        if (!response.ok) {
            throw new Error(`HTTP error! status: ${response.status}`);
        }

        const result = await response.json();

        if (result.token) {
            document.getElementById('result').innerText = 'Успешный вход!';
            console.log('Auth successful, token received:', result.token);
        } else {
            document.getElementById('result').innerText = 'Ошибка: токен не получен';
        }

    } catch (err) {
        console.error('Authentication error:', err);
        document.getElementById('result').innerText = 'Ошибка: ' + err.message;
    }
});