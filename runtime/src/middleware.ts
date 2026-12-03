import { Request, Response, NextFunction } from 'express';
import { PolicyEngine } from './policyEngine';
import { UserDatabase } from './database';

export function createAuthMiddleware(policyEngine: PolicyEngine, db: UserDatabase) {
    return async (req: Request, res: Response, next: NextFunction) => {
        // Extract user from header (in production, use proper JWT/session)
        const username = req.headers['x-user'] as string | undefined;

        let user = undefined;
        if (username) {
            user = db.getUserByUsername(username);
            if (!user) {
                return res.status(401).json({
                    error: 'Invalid user',
                    message: `User '${username}' not found`
                });
            }
        }

        // Check policy
        const accessResult = policyEngine.checkAccess({
            method: req.method,
            path: req.path,
            user
        });

        if (!accessResult.allowed) {
            return res.status(403).json({
                error: 'Access denied',
                reason: accessResult.reason,
                method: req.method,
                path: req.path,
                user: user?.username || 'anonymous'
            });
        }

        // Attach user to request for downstream handlers
        (req as any).safeApiUser = user;
        next();
    };
}
