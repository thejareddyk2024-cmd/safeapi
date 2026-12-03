import { User } from './types';

// In-memory database for demo purposes
export class UserDatabase {
    private users: Map<string, User>;
    private endpoints: Array<{ path: string; description: string }>;

    constructor() {
        this.users = new Map();
        this.endpoints = [];
        this.seedDemoData();
    }

    private seedDemoData() {
        // Seed users
        const users = [
            { id: 1, username: 'alice', role: 'admin' },
            { id: 2, username: 'bob', role: 'user' },
            { id: 3, username: 'charlie', role: 'moderator' },
            { id: 4, username: 'dave', role: 'guest' },
            { id: 5, username: 'eve', role: 'superadmin' }
        ];

        for (const user of users) {
            this.users.set(user.username, user);
        }

        // Seed endpoints
        this.endpoints = [
            { path: '/users', description: 'User management endpoints' },
            { path: '/posts', description: 'Blog post endpoints' },
            { path: '/public', description: 'Public content endpoints' },
            { path: '/admin/dashboard', description: 'Admin dashboard' },
            { path: '/admin/settings', description: 'Admin settings' }
        ];

        console.log('✓ Seeded demo data: 5 users, 5 endpoints');
    }

    getUserByUsername(username: string): User | undefined {
        return this.users.get(username);
    }

    getAllUsers(): User[] {
        return Array.from(this.users.values()).sort((a, b) =>
            a.username.localeCompare(b.username)
        );
    }

    getAllEndpoints() {
        return this.endpoints;
    }

    close() {
        // No-op for in-memory database
    }
}
