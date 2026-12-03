export interface Policy {
    path: string;
    method: 'GET' | 'POST' | 'PUT' | 'DELETE' | 'PATCH';
    role: string;
    action: 'ALLOW' | 'DENY';
    requireAuth: boolean;
}

export interface PolicyConfig {
    policies: Policy[];
}

export interface User {
    id: number;
    username: string;
    role: string;
}

export interface AccessRequest {
    method: string;
    path: string;
    user?: User;
}

export interface AccessResponse {
    allowed: boolean;
    reason?: string;
}
