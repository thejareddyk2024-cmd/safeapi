import express, { Request, Response } from 'express';
import cors from 'cors';
import { PolicyEngine } from './policyEngine';
import { UserDatabase } from './database';
import { createAuthMiddleware } from './middleware';
import { PolicyConfig } from './types';
import fs from 'fs';
import path from 'path';

const app = express();
const PORT = process.env.PORT || 3000;

// Middleware
app.use(cors());
app.use(express.json());

// Initialize database
const db = new UserDatabase();

// Load compiled policies
let policyEngine: PolicyEngine;
const policyPath = process.env.POLICY_FILE || path.join(__dirname, '..', '..', 'output', 'policies.json');

try {
    if (fs.existsSync(policyPath)) {
        const policyData = fs.readFileSync(policyPath, 'utf-8');
        const config: PolicyConfig = JSON.parse(policyData);
        policyEngine = new PolicyEngine(config.policies);
        console.log(`✓ Loaded ${config.policies.length} policies from ${policyPath}`);
    } else {
        console.warn(`⚠ Policy file not found: ${policyPath}`);
        console.warn('  Using default empty policy set. Compile a .safe file first.');
        policyEngine = new PolicyEngine([]);
    }
} catch (error) {
    console.error('Error loading policies:', error);
    process.exit(1);
}

// Apply auth middleware to protected routes
app.use('/users', createAuthMiddleware(policyEngine, db));
app.use('/posts', createAuthMiddleware(policyEngine, db));
app.use('/admin', createAuthMiddleware(policyEngine, db));
app.use('/public', createAuthMiddleware(policyEngine, db));

// API Routes
app.get('/users', (req: Request, res: Response) => {
    const users = db.getAllUsers();
    res.json({ users });
});

app.post('/users', (req: Request, res: Response) => {
    res.json({ message: 'User created', data: req.body });
});

app.put('/users', (req: Request, res: Response) => {
    res.json({ message: 'User updated', data: req.body });
});

app.delete('/users', (req: Request, res: Response) => {
    res.json({ message: 'User deleted', data: req.body });
});

app.get('/posts', (req: Request, res: Response) => {
    res.json({ posts: [
        { id: 1, title: 'First Post', author: 'alice' },
        { id: 2, title: 'Second Post', author: 'bob' }
    ]});
});

app.post('/posts', (req: Request, res: Response) => {
    res.json({ message: 'Post created', data: req.body });
});

app.put('/posts', (req: Request, res: Response) => {
    res.json({ message: 'Post updated', data: req.body });
});

app.delete('/posts', (req: Request, res: Response) => {
    res.json({ message: 'Post deleted', data: req.body });
});

app.get('/public', (req: Request, res: Response) => {
    res.json({ message: 'Public content', data: 'Anyone can see this' });
});

app.get('/admin/dashboard', (req: Request, res: Response) => {
    res.json({ message: 'Admin dashboard', stats: policyEngine.getPolicyStats() });
});

app.post('/admin/dashboard', (req: Request, res: Response) => {
    res.json({ message: 'Dashboard action performed', data: req.body });
});

app.get('/admin/settings', (req: Request, res: Response) => {
    res.json({ message: 'Admin settings', policies: policyEngine.getPolicies() });
});

app.put('/admin/settings', (req: Request, res: Response) => {
    res.json({ message: 'Settings updated', data: req.body });
});

// Health and info endpoints (no auth)
app.get('/health', (req: Request, res: Response) => {
    res.json({ status: 'ok', timestamp: new Date().toISOString() });
});

app.get('/api/info', (req: Request, res: Response) => {
    res.json({
        version: '1.0.0',
        compiler: 'SafeAPI C++20 Compiler',
        policies: policyEngine.getPolicyStats(),
        endpoints: db.getAllEndpoints()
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
    console.log(`✓ Policy enforcement active`);
    console.log('');
    console.log('Available users:');
    db.getAllUsers().forEach(u => {
        console.log(`  - ${u.username} (${u.role})`);
    });
    console.log('');
    console.log('Test with: curl -H "x-user: alice" http://localhost:3000/users');
    console.log('');
});

// Cleanup on exit
process.on('SIGINT', () => {
    db.close();
    process.exit(0);
});
