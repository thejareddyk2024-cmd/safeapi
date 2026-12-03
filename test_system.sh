#!/bin/bash
# SafeAPI End-to-End Test Script

echo "╔═══════════════════════════════════════════╗"
echo "║   SafeAPI System Test                     ║"
echo "╚═══════════════════════════════════════════╝"
echo ""

# Test 1: Check if server is running
echo "Test 1: Server Health Check"
curl -s http://localhost:20128/health | grep -q "ok" && echo "✓ Server is healthy" || echo "✗ Server health check failed"
echo ""

# Test 2: Get API info
echo "Test 2: API Information"
curl -s http://localhost:20128/api/info
echo ""
echo ""

# Test 3: Test authentication requirement
echo "Test 3: Authentication Enforcement"
echo "  Accessing /users without auth (should fail):"
curl -s http://localhost:20128/users | head -3
echo ""
echo ""

# Test 4: Test with valid user (admin)
echo "Test 4: Admin Access to /users (should succeed)"
curl -s -H "x-user: alice" http://localhost:20128/users | head -5
echo ""
echo ""

# Test 5: Test with regular user accessing admin endpoint
echo "Test 5: Regular User Access to /admin/dashboard (should fail)"
curl -s -H "x-user: bob" http://localhost:20128/admin/dashboard | head -3
echo ""
echo ""

# Test 6: Test admin accessing admin endpoint
echo "Test 6: Admin Access to /admin/dashboard (should succeed)"
curl -s -H "x-user: alice" http://localhost:20128/admin/dashboard
echo ""
echo ""

# Test 7: Test public endpoint
echo "Test 7: Public Endpoint Access"
curl -s http://localhost:20128/public
echo ""
echo ""

# Test 8: Test POST with different roles
echo "Test 8: POST /users by regular user (should fail)"
curl -s -X POST -H "x-user: bob" http://localhost:20128/users | head -3
echo ""
echo ""

echo "Test 9: POST /users by admin (should succeed)"
curl -s -X POST -H "x-user: alice" -H "Content-Type: application/json" \
  -d '{"name":"newuser"}' http://localhost:20128/users
echo ""
echo ""

# Test 10: Test DELETE permissions
echo "Test 10: DELETE /users by admin (should succeed)"
curl -s -X DELETE -H "x-user: alice" http://localhost:20128/users
echo ""
echo ""

echo "╔═══════════════════════════════════════════╗"
echo "║   Test Suite Complete                     ║"
echo "╚═══════════════════════════════════════════╝"
