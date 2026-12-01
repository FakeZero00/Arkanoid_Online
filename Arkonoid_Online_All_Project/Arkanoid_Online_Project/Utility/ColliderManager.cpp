#include "ColliderManager.h"
#include <vector>
#include <algorithm>
#include "Object.h"
#include "Component.h"
#include "Collider.h"
#include "RigidBody.h"
#include "Transform.h"
#include <cmath>
#include <cfloat>
using namespace std;

ColliderManager::ColliderManager(AppContext& ctx) : ctx(ctx) {}

bool ColliderManager::CheckCollision(Collider* colA, Collider* colB) {
	if (colA->type == ColliderType::Box && colB->type == ColliderType::Box) {
		return CheckBoxBox(static_cast<BoxCollider*>(colA), static_cast<BoxCollider*>(colB));
	}
	else if (colA->type == ColliderType::Sphere && colB->type == ColliderType::Sphere) {
		return CheckSphereSphere(static_cast<SphereCollider*>(colA), static_cast<SphereCollider*>(colB));
	}
	else if (colA->type == ColliderType::Box && colB->type == ColliderType::Sphere) {
		return CheckBoxSphere(static_cast<BoxCollider*>(colA), static_cast<SphereCollider*>(colB));
	}
	else if (colA->type == ColliderType::Sphere && colB->type == ColliderType::Box) {
		return CheckBoxSphere(static_cast<BoxCollider*>(colB), static_cast<SphereCollider*>(colA));
	}
	return false;
}

bool ColliderManager::CheckBoxBox(BoxCollider* colA, BoxCollider* colB) {
	Transform* trA = colA->gameObject->GetComponent<Transform>();
	Transform* trB = colB->gameObject->GetComponent<Transform>();

	vec3 localCenterA = (colA->localMin + colA->localMax) * 0.5f;
	vec3 localExtentA = (colA->localMax - colA->localMin) * 0.5f;
	vec3 localCenterB = (colB->localMin + colB->localMax) * 0.5f;
	vec3 localExtentB = (colB->localMax - colB->localMin) * 0.5f;

	vec3 centerA = vec3(trA->worldMatrix * vec4(localCenterA, 1.0f));
	vec3 centerB = vec3(trB->worldMatrix * vec4(localCenterB, 1.0f));
	vec3 dist = centerB - centerA;

	vec3 A[3], B[3];
	vec3 a, b;
	for (int i = 0; i < 3; ++i) {
		vec3 axisA = vec3(trA->worldMatrix[i]);
		a[i] = localExtentA[i] * glm::length(axisA);
		A[i] = glm::normalize(axisA);

		vec3 axisB = vec3(trB->worldMatrix[i]);
		b[i] = localExtentB[i] * glm::length(axisB);
		B[i] = glm::normalize(axisB);
	}

	const float EPSILON = 1e-5f;
	float R[3][3], AbsR[3][3];
	for (int i = 0; i < 3; ++i) {
		for (int j = 0; j < 3; ++j) {
			R[i][j] = glm::dot(A[i], B[j]);
			AbsR[i][j] = std::abs(R[i][j]) + EPSILON;
		}
	}

	vec3 t = vec3(glm::dot(dist, A[0]), glm::dot(dist, A[1]), glm::dot(dist, A[2]));

	for (int i = 0; i < 3; ++i) {
		float ra = a[i];
		float rb = b[0] * AbsR[i][0] + b[1] * AbsR[i][1] + b[2] * AbsR[i][2];
		if (std::abs(t[i]) > ra + rb) return false;
	}
	for (int i = 0; i < 3; ++i) {
		float ra = a[0] * AbsR[0][i] + a[1] * AbsR[1][i] + a[2] * AbsR[2][i];
		float rb = b[i];
		if (std::abs(glm::dot(dist, B[i])) > ra + rb) return false;
	}

	if (std::abs(t[2] * R[1][0] - t[1] * R[2][0]) > a[1] * AbsR[2][0] + a[2] * AbsR[1][0] + b[1] * AbsR[0][2] + b[2] * AbsR[0][1]) return false;
	if (std::abs(t[2] * R[1][1] - t[1] * R[2][1]) > a[1] * AbsR[2][1] + a[2] * AbsR[1][1] + b[0] * AbsR[0][2] + b[2] * AbsR[0][0]) return false;
	if (std::abs(t[2] * R[1][2] - t[1] * R[2][2]) > a[1] * AbsR[2][2] + a[2] * AbsR[1][2] + b[0] * AbsR[0][1] + b[1] * AbsR[0][0]) return false;

	if (std::abs(t[0] * R[2][0] - t[2] * R[0][0]) > a[0] * AbsR[2][0] + a[2] * AbsR[0][0] + b[1] * AbsR[1][2] + b[2] * AbsR[1][1]) return false;
	if (std::abs(t[0] * R[2][1] - t[2] * R[0][1]) > a[0] * AbsR[2][1] + a[2] * AbsR[0][1] + b[0] * AbsR[1][2] + b[2] * AbsR[1][0]) return false;
	if (std::abs(t[0] * R[2][2] - t[2] * R[0][2]) > a[0] * AbsR[2][2] + a[2] * AbsR[0][2] + b[0] * AbsR[1][1] + b[1] * AbsR[1][0]) return false;

	if (std::abs(t[1] * R[0][0] - t[0] * R[1][0]) > a[0] * AbsR[1][0] + a[1] * AbsR[0][0] + b[1] * AbsR[2][2] + b[2] * AbsR[2][1]) return false;
	if (std::abs(t[1] * R[0][1] - t[0] * R[1][1]) > a[0] * AbsR[1][1] + a[1] * AbsR[0][1] + b[0] * AbsR[2][2] + b[2] * AbsR[2][0]) return false;
	if (std::abs(t[1] * R[0][2] - t[0] * R[1][2]) > a[0] * AbsR[1][2] + a[1] * AbsR[0][2] + b[0] * AbsR[2][1] + b[1] * AbsR[2][0]) return false;

	return true;
}

bool ColliderManager::CheckSphereSphere(SphereCollider* colA, SphereCollider* colB) {
	vec3 diff = colB->worldCenter - colA->worldCenter;
	float rSum = colA->worldRadius + colB->worldRadius;
	return glm::dot(diff, diff) <= (rSum * rSum);
}

bool ColliderManager::CheckBoxSphere(BoxCollider* box, SphereCollider* sphere) {
	Transform* boxTr = box->gameObject->GetComponent<Transform>();
	mat4 invBoxMatrix = glm::inverse(boxTr->worldMatrix);
	vec3 localSphereCenter = vec3(invBoxMatrix * vec4(sphere->worldCenter, 1.0f));

	vec3 localClosestPoint(
		glm::clamp(localSphereCenter.x, box->localMin.x, box->localMax.x),
		glm::clamp(localSphereCenter.y, box->localMin.y, box->localMax.y),
		glm::clamp(localSphereCenter.z, box->localMin.z, box->localMax.z)
	);

	vec3 worldClosestPoint = vec3(boxTr->worldMatrix * vec4(localClosestPoint, 1.0f));
	vec3 diff = worldClosestPoint - sphere->worldCenter;
	return glm::dot(diff, diff) <= (sphere->worldRadius * sphere->worldRadius);
}

bool ColliderManager::IntersectBoxBox(const ColliderProxy& a, const ColliderProxy& b, vec3& outNormal, float& outPenetration) {
	vec3 dist = b.worldCenter - a.worldCenter;

	const float EPSILON = 1e-5f;
	float R[3][3], AbsR[3][3];
	for (int i = 0; i < 3; ++i) {
		for (int j = 0; j < 3; ++j) {
			R[i][j] = glm::dot(a.axes[i], b.axes[j]);
			AbsR[i][j] = std::abs(R[i][j]) + EPSILON;
		}
	}

	vec3 t(glm::dot(dist, a.axes[0]), glm::dot(dist, a.axes[1]), glm::dot(dist, a.axes[2]));

	float minOverlap = FLT_MAX;
	vec3 bestAxis(0.0f, 1.0f, 0.0f);

	// 1. A의 3개 축 검사 + 최소 침투 깊이 동시 추적
	for (int i = 0; i < 3; ++i) {
		float ra = a.halfExtents[i];
		float rb = b.halfExtents[0] * AbsR[i][0] + b.halfExtents[1] * AbsR[i][1] + b.halfExtents[2] * AbsR[i][2];
		float overlap = (ra + rb) - std::abs(t[i]);
		if (overlap < 0.0f) return false;
		if (overlap < minOverlap) {
			minOverlap = overlap;
			bestAxis = a.axes[i];
		}
	}

	// 2. B의 3개 축 검사 + 최소 침투 깊이 동시 추적
	for (int i = 0; i < 3; ++i) {
		float ra = a.halfExtents[0] * AbsR[0][i] + a.halfExtents[1] * AbsR[1][i] + a.halfExtents[2] * AbsR[2][i];
		float rb = b.halfExtents[i];
		float overlap = (ra + rb) - std::abs(glm::dot(dist, b.axes[i]));
		if (overlap < 0.0f) return false;
		if (overlap < minOverlap) {
			minOverlap = overlap;
			bestAxis = b.axes[i];
		}
	}

	// 3. 나머지 9개 외적 분리축 검사
	const vec3& ea = a.halfExtents;
	const vec3& eb = b.halfExtents;

	if (std::abs(t[2] * R[1][0] - t[1] * R[2][0]) > ea[1] * AbsR[2][0] + ea[2] * AbsR[1][0] + eb[1] * AbsR[0][2] + eb[2] * AbsR[0][1]) return false;
	if (std::abs(t[2] * R[1][1] - t[1] * R[2][1]) > ea[1] * AbsR[2][1] + ea[2] * AbsR[1][1] + eb[0] * AbsR[0][2] + eb[2] * AbsR[0][0]) return false;
	if (std::abs(t[2] * R[1][2] - t[1] * R[2][2]) > ea[1] * AbsR[2][2] + ea[2] * AbsR[1][2] + eb[0] * AbsR[0][1] + eb[1] * AbsR[0][0]) return false;

	if (std::abs(t[0] * R[2][0] - t[2] * R[0][0]) > ea[0] * AbsR[2][0] + ea[2] * AbsR[0][0] + eb[1] * AbsR[1][2] + eb[2] * AbsR[1][1]) return false;
	if (std::abs(t[0] * R[2][1] - t[2] * R[0][1]) > ea[0] * AbsR[2][1] + ea[2] * AbsR[0][1] + eb[0] * AbsR[1][2] + eb[2] * AbsR[1][0]) return false;
	if (std::abs(t[0] * R[2][2] - t[2] * R[0][2]) > ea[0] * AbsR[2][2] + ea[2] * AbsR[0][2] + eb[0] * AbsR[1][1] + eb[1] * AbsR[1][0]) return false;

	if (std::abs(t[1] * R[0][0] - t[0] * R[1][0]) > ea[0] * AbsR[1][0] + ea[1] * AbsR[0][0] + eb[1] * AbsR[2][2] + eb[2] * AbsR[2][1]) return false;
	if (std::abs(t[1] * R[0][1] - t[0] * R[1][1]) > ea[0] * AbsR[1][1] + ea[1] * AbsR[0][1] + eb[0] * AbsR[2][2] + eb[2] * AbsR[2][0]) return false;
	if (std::abs(t[1] * R[0][2] - t[0] * R[1][2]) > ea[0] * AbsR[1][2] + ea[1] * AbsR[0][2] + eb[0] * AbsR[2][1] + eb[1] * AbsR[2][0]) return false;

	outPenetration = minOverlap;
	outNormal = (glm::dot(dist, bestAxis) > 0.0f) ? bestAxis : -bestAxis;
	return true;
}

bool ColliderManager::IntersectSphereSphere(const ColliderProxy& a, const ColliderProxy& b, vec3& outNormal, float& outPenetration) {
	vec3 diff = b.worldCenter - a.worldCenter;
	float rSum = a.radius + b.radius;
	float distSq = glm::dot(diff, diff);

	if (distSq > rSum * rSum) return false;

	float dist = std::sqrt(distSq);
	if (dist > 0.0001f) {
		outNormal = diff / dist;
		outPenetration = rSum - dist;
	}
	else {
		outNormal = vec3(0.0f, 1.0f, 0.0f);
		outPenetration = rSum;
	}
	return true;
}

bool ColliderManager::IntersectBoxSphere(const ColliderProxy& boxProxy, const ColliderProxy& sphereProxy, vec3& outNormal, float& outPenetration) {
	BoxCollider* box = static_cast<BoxCollider*>(boxProxy.col);
	mat4 invBoxMatrix = glm::inverse(boxProxy.tr->worldMatrix);
	vec3 localSphereCenter = vec3(invBoxMatrix * vec4(sphereProxy.worldCenter, 1.0f));

	bool isInside = (localSphereCenter.x > box->localMin.x && localSphereCenter.x < box->localMax.x &&
		localSphereCenter.y > box->localMin.y && localSphereCenter.y < box->localMax.y &&
		localSphereCenter.z > box->localMin.z && localSphereCenter.z < box->localMax.z);

	if (isInside) {
		float distToMinX = localSphereCenter.x - box->localMin.x;
		float distToMaxX = box->localMax.x - localSphereCenter.x;
		float distToMinY = localSphereCenter.y - box->localMin.y;
		float distToMaxY = box->localMax.y - localSphereCenter.y;
		float distToMinZ = localSphereCenter.z - box->localMin.z;
		float distToMaxZ = box->localMax.z - localSphereCenter.z;

		float minDist = distToMinX;
		vec3 localNormal(-1.0f, 0.0f, 0.0f);

		if (distToMaxX < minDist) { minDist = distToMaxX; localNormal = vec3(1.0f, 0.0f, 0.0f); }
		if (distToMinY < minDist) { minDist = distToMinY; localNormal = vec3(0.0f, -1.0f, 0.0f); }
		if (distToMaxY < minDist) { minDist = distToMaxY; localNormal = vec3(0.0f, 1.0f, 0.0f); }
		if (distToMinZ < minDist) { minDist = distToMinZ; localNormal = vec3(0.0f, 0.0f, -1.0f); }
		if (distToMaxZ < minDist) { minDist = distToMaxZ; localNormal = vec3(0.0f, 0.0f, 1.0f); }

		outNormal = glm::normalize(vec3(boxProxy.tr->worldMatrix * vec4(localNormal, 0.0f)));
		outPenetration = sphereProxy.radius + minDist;
		return true;
	}

	vec3 localClosest(
		glm::clamp(localSphereCenter.x, box->localMin.x, box->localMax.x),
		glm::clamp(localSphereCenter.y, box->localMin.y, box->localMax.y),
		glm::clamp(localSphereCenter.z, box->localMin.z, box->localMax.z)
	);

	vec3 worldClosest = vec3(boxProxy.tr->worldMatrix * vec4(localClosest, 1.0f));
	vec3 sphereDir = sphereProxy.worldCenter - worldClosest;
	float distSq = glm::dot(sphereDir, sphereDir);

	if (distSq > sphereProxy.radius * sphereProxy.radius) return false;

	float dist = std::sqrt(distSq);
	if (dist > 0.0001f) {
		outNormal = sphereDir / dist;
		outPenetration = sphereProxy.radius - dist;
	}
	else {
		outNormal = vec3(0.0f, 1.0f, 0.0f);
		outPenetration = sphereProxy.radius;
	}
	return true;
}

bool ColliderManager::TestNarrowPhase(const ColliderProxy& a, const ColliderProxy& b, vec3& outNormal, float& outPenetration) {
	if (a.col->type == ColliderType::Box && b.col->type == ColliderType::Box) {
		return IntersectBoxBox(a, b, outNormal, outPenetration);
	}
	if (a.col->type == ColliderType::Sphere && b.col->type == ColliderType::Sphere) {
		return IntersectSphereSphere(a, b, outNormal, outPenetration);
	}
	if (a.col->type == ColliderType::Box && b.col->type == ColliderType::Sphere) {
		return IntersectBoxSphere(a, b, outNormal, outPenetration);
	}
	if (a.col->type == ColliderType::Sphere && b.col->type == ColliderType::Box) {
		bool hit = IntersectBoxSphere(b, a, outNormal, outPenetration);
		if (hit) outNormal = -outNormal; // A(Sphere) -> B(Box) 방향 보장
		return hit;
	}
	return false;
}

void ColliderManager::Update() {
	vector<Collider*>& collisionObjects = ctx.CollisionObjects;
	proxies.clear();
	proxies.reserve(collisionObjects.size());

	// 1단계: 프레임당 1회 Transform/RigidBody 캐싱 및 월드 AABB 산출 (O(N))
	for (Collider* col : collisionObjects) {
		if (!col || !col->gameObject || !col->gameObject->isValid) continue;

		Transform* tr = col->gameObject->GetComponent<Transform>();
		if (!tr) continue;

		ColliderProxy p;
		p.col = col;
		p.tr = tr;
		p.rb = col->gameObject->GetComponent<RigidBody>();
		p.hasRigidBody = (p.rb != nullptr);
		p.isDynamic = (p.rb != nullptr && !p.rb->isKinematic);

		if (col->type == ColliderType::Box) {
			BoxCollider* box = static_cast<BoxCollider*>(col);
			vec3 localCenter = (box->localMin + box->localMax) * 0.5f;
			vec3 localExtent = (box->localMax - box->localMin) * 0.5f;

			p.worldCenter = vec3(tr->worldMatrix * vec4(localCenter, 1.0f));

			vec3 worldExtent(0.0f);
			for (int i = 0; i < 3; ++i) {
				vec3 scaledAxis = vec3(tr->worldMatrix[i]);
				float len = glm::length(scaledAxis);
				p.halfExtents[i] = localExtent[i] * len;
				p.axes[i] = (len > 1e-6f) ? (scaledAxis / len) : vec3(i == 0, i == 1, i == 2);

				// OBB의 3개 월드 축 벡터 절대값 합 = 외접 월드 AABB 반-크기
				vec3 extVec = scaledAxis * localExtent[i];
				worldExtent.x += std::abs(extVec.x);
				worldExtent.y += std::abs(extVec.y);
				worldExtent.z += std::abs(extVec.z);
			}

			p.aabbMin = p.worldCenter - worldExtent;
			p.aabbMax = p.worldCenter + worldExtent;
		}
		else if (col->type == ColliderType::Sphere) {
			SphereCollider* sphere = static_cast<SphereCollider*>(col);
			p.worldCenter = sphere->worldCenter;
			p.radius = sphere->worldRadius;
			vec3 rVec(p.radius);
			p.aabbMin = p.worldCenter - rVec;
			p.aabbMax = p.worldCenter + rVec;
		}

		proxies.push_back(p);
	}

	// 2단계: Broad-Phase (X축 기준 Sweep and Prune 정렬)
	std::sort(proxies.begin(), proxies.end(),
		[](const ColliderProxy& a, const ColliderProxy& b) {
			return a.aabbMin.x < b.aabbMin.x;
		});

	// 3단계: Broad-Phase AABB 필터링 후 Narrow-Phase 정밀 판정 및 활성 접촉 수집
	const size_t count = proxies.size();
	for (size_t i = 0; i < count; ++i) {
		ColliderProxy& a = proxies[i];

		for (size_t j = i + 1; j < count; ++j) {
			ColliderProxy& b = proxies[j];

			// X축 정렬 상태이므로 B의 최소 X가 A의 최대 X를 넘어가면 이후 쌍은 모두 비충돌
			if (b.aabbMin.x > a.aabbMax.x) break;

			// 둘 다 RigidBody가 없는 순수 정적(Static) 오브젝트이고 트리거도 아니면 건너뜀
			if (!a.hasRigidBody && !b.hasRigidBody && !a.col->isTrigger && !b.col->isTrigger) {
				continue;
			}

			// 나머지 Y, Z축 AABB 겹침 검사
			bool aabbOverlap = (a.aabbMin.y <= b.aabbMax.y && a.aabbMax.y >= b.aabbMin.y) &&
				(a.aabbMin.z <= b.aabbMax.z && a.aabbMax.z >= b.aabbMin.z);
			if (!aabbOverlap) continue;

			vec3 normal(0.0f, 1.0f, 0.0f);
			float penetration = 0.0f;
			if (!TestNarrowPhase(a, b, normal, penetration)) continue;

			// 물리 충돌 해소
			if (!a.col->isTrigger && !b.col->isTrigger) {
				if (a.isDynamic || b.isDynamic) {
					ResolveCollision(a, b, normal, penetration);
				}
			}

			// 이번 프레임에 실제로 겹친 접촉 쌍 기록
			a.currColliding.push_back(b.col);
			b.currColliding.push_back(a.col);
		}
	}

	// 4단계: 이전 프레임 접촉 목록과 비교하여 OnTriggerEnter / Stay / Exit 일괄 호출
	for (ColliderProxy& p : proxies) {
		if (!p.col->gameObject || !p.col->gameObject->isValid) continue;

		vector<Collider*>& prevColliding = p.col->collidingColliders;
		vector<Collider*>& currColliding = p.currColliding;

		for (Collider* otherCol : currColliding) {
			bool wasColliding = (std::find(prevColliding.begin(), prevColliding.end(), otherCol) != prevColliding.end());
			if (!wasColliding) {
				for (auto& comp : p.col->gameObject->components) {
					comp->OnTriggerEnter(otherCol->gameObject);
				}
			}
			else {
				for (auto& comp : p.col->gameObject->components) {
					comp->OnTriggerStay(otherCol->gameObject);
				}
			}
		}

		for (Collider* prevCol : prevColliding) {
			bool stillColliding = (std::find(currColliding.begin(), currColliding.end(), prevCol) != currColliding.end());
			if (!stillColliding) {
				bool stillAlive = (std::find(collisionObjects.begin(), collisionObjects.end(), prevCol) != collisionObjects.end());
				if (stillAlive && prevCol->gameObject && prevCol->gameObject->isValid) {
					for (auto& comp : p.col->gameObject->components) {
						comp->OnTriggerExit(prevCol->gameObject);
					}
				}
			}
		}

		prevColliding = std::move(currColliding);
	}
}

float ColliderManager::CombineFriction(float coefA, float coefB) {
	return (coefA + coefB) * 0.5f;
}

float ColliderManager::CombineRestitution(float restA, float restB) {
	return std::min(restA, restB);
}

void ColliderManager::ResolveCollisionWithFriction(const ColliderProxy& a, const ColliderProxy& b, const vec3& collisionNormal) {
	if (!a.isDynamic && !b.isDynamic) return;

	float mu_s = CombineFriction(a.col->staticFriction, b.col->staticFriction);
	float mu_d = CombineFriction(a.col->dynamicFriction, b.col->dynamicFriction);

	vec3 velA = a.isDynamic ? a.rb->velocity : vec3(0.0f);
	vec3 velB = b.isDynamic ? b.rb->velocity : vec3(0.0f);
	vec3 relativeVel = velB - velA;

	float normalVelMag = glm::dot(relativeVel, collisionNormal);
	if (normalVelMag < 0.0f) {
		vec3 normalVelocity = normalVelMag * collisionNormal;
		vec3 tangentVelocity = relativeVel - normalVelocity;
		float tangentSpeed = glm::length(tangentVelocity);

		if (tangentSpeed > 0.0001f) {
			vec3 tangentDir = tangentVelocity / tangentSpeed;
			float normalForceImpact = std::abs(normalVelMag);

			vec3 frictionImpulse(0.0f);
			if (tangentSpeed <= normalForceImpact * mu_s) {
				frictionImpulse = tangentVelocity;
			}
			else {
				float frictionDecel = normalForceImpact * mu_d;
				frictionImpulse = tangentDir * std::min(frictionDecel, tangentSpeed);
			}

			if (a.isDynamic) a.rb->velocity += frictionImpulse;
			if (b.isDynamic) b.rb->velocity -= frictionImpulse;
		}
	}
}

void ColliderManager::ResolveCollision(const ColliderProxy& a, const ColliderProxy& b, const vec3& collisionNormal, float penetration) {
	float invMassA = (a.isDynamic && a.rb->mass > 0.0f) ? (1.0f / a.rb->mass) : 0.0f;
	float invMassB = (b.isDynamic && b.rb->mass > 0.0f) ? (1.0f / b.rb->mass) : 0.0f;
	if (invMassA + invMassB == 0.0f) return;

	const float percent = 0.4f;
	const float slop = 0.002f;
	vec3 correction = std::max(penetration - slop, 0.0f) / (invMassA + invMassB) * percent * collisionNormal;

	if (invMassA > 0.0f) a.tr->Translate(-invMassA * correction, true);
	if (invMassB > 0.0f) b.tr->Translate(invMassB * correction, true);

	vec3 velA = a.isDynamic ? a.rb->velocity : vec3(0.0f);
	vec3 velB = b.isDynamic ? b.rb->velocity : vec3(0.0f);
	vec3 relativeVel = velB - velA;

	float velAlongNormal = glm::dot(relativeVel, collisionNormal);
	if (velAlongNormal > 0.0f) return;

	float e = CombineRestitution(a.col->bounciness, b.col->bounciness);
	if (std::abs(velAlongNormal) < 0.2f) e = 0.0f;

	float j = -(1.0f + e) * velAlongNormal / (invMassA + invMassB);
	vec3 impulse = j * collisionNormal;

	if (invMassA > 0.0f) a.rb->velocity -= invMassA * impulse;
	if (invMassB > 0.0f) b.rb->velocity += invMassB * impulse;

	ResolveCollisionWithFriction(a, b, collisionNormal);
}