#pragma once
#include "Collider.h"
#include "BoxCollider.h"
#include "SphereCollider.h"
#include <vector>

class Transform;
class RigidBody;
class AppContext;

class ColliderManager {
public:
	ColliderManager(AppContext& ctx);

	bool CheckCollision(Collider* colA, Collider* colB);

	bool CheckBoxBox(BoxCollider* colA, BoxCollider* colB);
	bool CheckSphereSphere(SphereCollider* colA, SphereCollider* colB);
	bool CheckBoxSphere(BoxCollider* box, SphereCollider* sphere);

	void Update();

private:
	struct ColliderProxy {
		Collider* col = nullptr;
		Transform* tr = nullptr;
		RigidBody* rb = nullptr;
		bool hasRigidBody = false; // Dynamic 또는 Kinematic
		bool isDynamic = false;    // 순수 물리 반발력(ResolveCollision) 적용 대상

		vec3 aabbMin = vec3(0.0f);
		vec3 aabbMax = vec3(0.0f);

		// 캐싱된 월드 공간 OBB / Sphere 데이터
		vec3 worldCenter = vec3(0.0f);
		vec3 axes[3] = { vec3(1,0,0), vec3(0,1,0), vec3(0,0,1) };
		vec3 halfExtents = vec3(0.0f);
		float radius = 0.0f;

		std::vector<Collider*> currColliding; // 이번 프레임에 충돌한 콜라이더 목록
	};

	AppContext& ctx;
	std::vector<ColliderProxy> proxies;

	float CombineFriction(float coefA, float coefB);
	float CombineRestitution(float restA, float restB);

	void ResolveCollisionWithFriction(const ColliderProxy& a, const ColliderProxy& b, const vec3& collisionNormal);
	void ResolveCollision(const ColliderProxy& a, const ColliderProxy& b, const vec3& collisionNormal, float penetration);

	bool TestNarrowPhase(const ColliderProxy& a, const ColliderProxy& b, vec3& outNormal, float& outPenetration);
	bool IntersectBoxBox(const ColliderProxy& a, const ColliderProxy& b, vec3& outNormal, float& outPenetration);
	bool IntersectSphereSphere(const ColliderProxy& a, const ColliderProxy& b, vec3& outNormal, float& outPenetration);
	bool IntersectBoxSphere(const ColliderProxy& box, const ColliderProxy& sphere, vec3& outNormal, float& outPenetration);
};