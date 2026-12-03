import { Policy, AccessRequest, AccessResponse } from './types';

export class PolicyEngine {
    private policies: Policy[];

    constructor(policies: Policy[]) {
        this.policies = policies;
    }

    checkAccess(request: AccessRequest): AccessResponse {
        const { method, path, user } = request;

        // Find applicable policies
        const applicablePolicies = this.policies.filter(
            p => p.path === path && p.method === method
        );

        if (applicablePolicies.length === 0) {
            return { allowed: false, reason: 'No policy defined for this endpoint' };
        }

        // Check authentication requirement
        const requiresAuth = applicablePolicies.some(p => p.requireAuth);
        if (requiresAuth && !user) {
            return { allowed: false, reason: 'Authentication required' };
        }

        if (!user) {
            // No user but auth not required - check for guest policies
            const guestPolicy = applicablePolicies.find(
                p => !p.requireAuth && p.action === 'ALLOW'
            );
            return {
                allowed: !!guestPolicy,
                reason: guestPolicy ? 'Access granted' : 'Access denied'
            };
        }

        // Check role-based policies
        const userRole = user.role;

        // Check for explicit DENY
        const denied = applicablePolicies.some(
            p => p.role === userRole && p.action === 'DENY'
        );
        if (denied) {
            return { allowed: false, reason: `Access denied for role '${userRole}'` };
        }

        // Check for explicit ALLOW
        const allowed = applicablePolicies.some(
            p => p.role === userRole && p.action === 'ALLOW'
        );

        return {
            allowed,
            reason: allowed ? 'Access granted' : `No policy allows role '${userRole}'`
        };
    }

    getPolicies(): Policy[] {
        return this.policies;
    }

    getPolicyStats() {
        const endpoints = new Set(this.policies.map(p => p.path));
        const roles = new Set(this.policies.map(p => p.role));
        const methods = new Set(this.policies.map(p => p.method));

        return {
            totalPolicies: this.policies.length,
            uniqueEndpoints: endpoints.size,
            uniqueRoles: roles.size,
            methods: Array.from(methods),
            authRequired: this.policies.filter(p => p.requireAuth).length
        };
    }
}
