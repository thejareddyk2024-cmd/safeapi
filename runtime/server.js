const express = require('express');
const cors = require('cors');
const fs = require('fs');
const path = require('path');

const app = express();
const PORT = process.env.PORT || 3000;

// Middleware
app.use(cors());
app.use(express.json());

// In-memory user database
const users = new Map([
    ['alice', { id: 1, username: 'alice', role: 'admin' }],
    ['bob', { id: 2, username: 'bob', role: 'user' }],
    ['charlie', { id: 3, username: 'charlie', role: 'moderator' }],
    ['dave', { id: 4, username: 'dave', role: 'guest' }],
    ['eve', { id: 5, username: 'eve', role: 'superadmin' }]
]);

// Load policies
let policies = [];
const policyPath = process.env.POLICY_FILE || path.join(__dirname, '..', 'output', 'policies.json');

try {
    if (fs.existsSync(policyPath)) {
        const policyData = JSON.parse(fs.readFileSync(policyPath, 'utf-8'));
        policies = policyData.policies || [];
        console.log(`✓ Loaded ${policies.length} policies from ${policyPath}`);
    } else {
        console.warn(`⚠ Policy file not found: ${policyPath}`);
    }
} catch (error) {
    console.error('Error loading policies:', error.message);
    process.exit(1);
}

// Policy enforcement engine
function checkAccess(method, path, user) {
    const applicable = policies.filter(p => p.path === path && p.method === method);

    if (applicable.length === 0) {
        return { allowed: false, reason: 'No policy defined for this endpoint' };
    }

    const requiresAuth = applicable.some(p => p.requireAuth);
    if (requiresAuth && !user) {
        return { allowed: false, reason: 'Authentication required' };
    }

    if (!user) {
        const guestPolicy = applicable.find(p => !p.requireAuth && p.action === 'ALLOW');
        return {
            allowed: !!guestPolicy,
            reason: guestPolicy ? 'Access granted' : 'Access denied'
        };
    }

    const userRole = user.role;
    const denied = applicable.some(p => p.role === userRole && p.action === 'DENY');
    if (denied) {
        return { allowed: false, reason: `Access denied for role '${userRole}'` };
    }

    const allowed = applicable.some(p => p.role === userRole && p.action === 'ALLOW');
    return {
        allowed,
        reason: allowed ? 'Access granted' : `No policy allows role '${userRole}'`
    };
}

// Auth middleware
function authMiddleware(req, res, next) {
    const username = req.headers['x-user'];

    let user = undefined;
    if (username) {
        user = users.get(username);
        if (!user) {
            return res.status(401).json({
                error: 'Invalid user',
                message: `User '${username}' not found`
            });
        }
    }

    const accessResult = checkAccess(req.method, req.path, user);

    if (!accessResult.allowed) {
        return res.status(403).json({
            error: 'Access denied',
            reason: accessResult.reason,
            method: req.method,
            path: req.path,
            user: user?.username || 'anonymous'
        });
    }

    req.safeApiUser = user;
    next();
}

// Apply middleware to protected routes
app.use('/users', authMiddleware);
app.use('/posts', authMiddleware);
app.use('/admin', authMiddleware);
app.use('/public', authMiddleware);

// API Routes
app.get('/users', (req, res) => {
    res.json({ users: Array.from(users.values()) });
});

app.post('/users', (req, res) => {
    res.json({ message: 'User created', data: req.body });
});

app.put('/users', (req, res) => {
    res.json({ message: 'User updated', data: req.body });
});

app.delete('/users', (req, res) => {
    res.json({ message: 'User deleted', data: req.body });
});

app.get('/posts', (req, res) => {
    res.json({
        posts: [
            { id: 1, title: 'First Post', author: 'alice' },
            { id: 2, title: 'Second Post', author: 'bob' }
        ]
    });
});

app.post('/posts', (req, res) => {
    res.json({ message: 'Post created', data: req.body });
});

app.put('/posts', (req, res) => {
    res.json({ message: 'Post updated', data: req.body });
});

app.delete('/posts', (req, res) => {
    res.json({ message: 'Post deleted', data: req.body });
});

app.get('/public', (req, res) => {
    res.json({ message: 'Public content', data: 'Anyone can see this' });
});

app.get('/admin/dashboard', (req, res) => {
    res.json({ message: 'Admin dashboard', user: req.safeApiUser });
});

app.post('/admin/dashboard', (req, res) => {
    res.json({ message: 'Dashboard action performed', data: req.body });
});

app.get('/admin/settings', (req, res) => {
    res.json({ message: 'Admin settings', policies: policies.length });
});

app.put('/admin/settings', (req, res) => {
    res.json({ message: 'Settings updated', data: req.body });
});

// Health endpoint (no auth)
app.get('/health', (req, res) => {
    res.json({ status: 'ok', timestamp: new Date().toISOString() });
});

app.get('/api/info', (req, res) => {
    const endpoints = new Set(policies.map(p => p.path));
    const roles = new Set(policies.map(p => p.role));

    res.json({
        version: '1.0.0',
        compiler: 'SafeAPI Compiler',
        stats: {
            policies: policies.length,
            endpoints: endpoints.size,
            roles: roles.size
        },
        users: Array.from(users.values())
    });
});

// Start server
app.listen(PORT, () => {
    console.log('');
    console.log('╔═══════════════════════════════════════════╗');
    console.log('║   SafeAPI Runtime Server                  ║');
    console.log('╚═══════════════════════════════════════════╝');
    console.log('');
    console.log(`✓ Server running on http://localhost:${PORT}`);
    console.log(`✓ Policy enforcement active (${policies.length} policies)`);
    console.log('');
    console.log('Available users:');
    users.forEach(u => {
        console.log(`  - ${u.username} (${u.role})`);
    });
    console.log('');
    console.log('Test commands:');
    console.log(`  curl -H "x-user: alice" http://localhost:${PORT}/users`);
    console.log(`  curl -H "x-user: bob" http://localhost:${PORT}/posts`);
    console.log(`  curl http://localhost:${PORT}/api/info`);
    console.log('');
});
