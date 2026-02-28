// Simple static file server for the Pulse client.
// Serves everything under client/web over HTTP and automatically
// opens the authorization page in the default browser on startup.

const express = require('express');
const path = require('path');
const open = require('open');

const app = express();
const port = process.env.PORT || 50502;
const root = path.join(__dirname, 'web');

// serve static assets
app.use(express.static(root));

// always redirect root to the login page
app.get('/', (req, res) => {
    res.redirect('/authorisation/authorisation.html');
});

app.listen(port, () => {
    console.log(`Client server listening on http://localhost:${port}`);
    // open default browser to the login page
    open(`http://localhost:${port}`).catch(() => {
        console.warn('Unable to automatically open browser');
    });
});
