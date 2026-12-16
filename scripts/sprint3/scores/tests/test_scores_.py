import json
import random
import string
import requests

BASE_URL = "http://127.0.0.1:8080"
CONFIG_PATH = "data/config.json"
DEFAULT_BAG_CAPACITY = 3


class LocalServer:
    def __init__(self, base_url=BASE_URL):
        self.base_url = base_url

    def request(self, method, headers, path, json_data=None):
        if not path.startswith("/"):
            path = "/" + path
        return requests.request(method, f"{self.base_url}{path}", headers=headers, json=json_data)


def check_allow(allow_header, expected_methods):
    actual = {m.strip() for m in allow_header.split(",")}
    assert actual == expected_methods, f"Ожидались методы {expected_methods}, получены {actual}"


def is_point_on_roads(roads, point):
    px, py = point[0], point[1]
    half_width = 0.4
    for road in roads:
        x0, y0 = road["x0"], road["y0"]
        x1 = road.get("x1", x0)
        y1 = road.get("y1", y0)
        min_x, max_x = min(x0, x1) - half_width, max(x0, x1) + half_width
        min_y, max_y = min(y0, y1) - half_width, max(y0, y1) + half_width
        if min_x <= px <= max_x and min_y <= py <= max_y:
            return True
    return False


def join_to_map(server, name, map_id):
    return server.request(
        "POST",
        {"content-type": "application/json"},
        "/api/v1/game/join",
        {"userName": name, "mapId": map_id},
    )


def tick(server, time_delta):
    res = server.request(
        "POST",
        {"content-type": "application/json"},
        "/api/v1/game/tick",
        {"timeDelta": time_delta},
    )
    assert res.status_code == 200, f"Ошибка тика: {res.text}"


def test_map_invalid_verb(server, map_dict):
    map_id = map_dict["id"]
    for method in ["OPTIONS", "POST", "PUT", "PATCH", "DELETE"]:
        res = server.request(method, {}, f"/api/v1/maps/{map_id}")
        assert res.status_code == 405
        assert res.headers["content-type"] == "application/json"
        assert res.headers["cache-control"] == "no-cache"
        check_allow(res.headers["allow"], {"GET", "HEAD"})
        res_json = res.json()
        assert res_json["code"] == "invalidMethod"
        assert res_json.get("message")


def test_map_not_found(server):
    for method in ["GET", "HEAD"]:
        for _ in range(3):
            bad_id = "".join(random.choices(string.ascii_letters + string.digits, k=8))
            res = server.request(method, {}, f"/api/v1/maps/__{bad_id}")
            assert res.status_code == 404
            assert res.headers["content-type"] == "application/json"
            assert res.headers["cache-control"] == "no-cache"
            if method != "HEAD":
                res_json = res.json()
                assert res_json["code"] == "mapNotFound"
                assert res_json.get("message")
            else:
                assert "" == res.text


def test_map_success(server, map_dict):
    expected = dict(map_dict)
    expected.pop("dogSpeed", None)
    expected.pop("bagCapacity", None)
    for method in ["GET", "HEAD"]:
        res = server.request(method, {}, f"/api/v1/maps/{expected['id']}")
        assert res.status_code == 200
        assert res.headers["content-type"] == "application/json"
        if method != "HEAD":
            assert expected == res.json(), f"Несовпадение карты:\nОжидалось: {expected}\nПолучено: {res.json()}"
        else:
            assert "" == res.text


def test_state_invalid_verb(server):
    for method in ["OPTIONS", "POST", "PUT", "PATCH", "DELETE"]:
        res = server.request(method, {}, "/api/v1/game/state")
        assert res.status_code == 405
        assert res.headers["content-type"] == "application/json"
        assert res.headers["cache-control"] == "no-cache"
        check_allow(res.headers["allow"], {"GET", "HEAD"})
        res_json = res.json()
        assert res_json["code"] == "invalidMethod"
        assert res_json.get("message")


def add_user_and_wait_loot(server, name, map_id):
    res = join_to_map(server, name, map_id)
    assert res.status_code == 200, f"Не удалось войти в игру: {res.text}"
    token = res.json()["authToken"]
    for _ in range(4):
        tick(server, 5000 * 1000)
    return token


def test_state_success(server, map_dict):
    map_id = map_dict["id"]
    for method in ["HEAD", "GET"]:
        for i, name in enumerate([f"user1_{method}", f"user2_{method}"]):
            token = add_user_and_wait_loot(server, name, map_id)
            header = {"content-type": "application/json", "authorization": f"Bearer {token}"}
            res = server.request(method, header, "api/v1/game/state")

            assert res.status_code == 200
            assert res.headers["content-type"] == "application/json"
            assert res.headers["cache-control"] == "no-cache"

            if method != "HEAD":
                res_json = res.json()
                for _, player in res_json["players"].items():
                    assert isinstance(player["pos"], list) and len(player["pos"]) == 2
                    assert is_point_on_roads(map_dict["roads"], player["pos"])
                    assert player["speed"] == [0.0, 0.0]
                    assert isinstance(player["dir"], str) and len(player["dir"]) == 1
                    assert isinstance(player["bag"], list)
                    assert len(player["bag"]) <= DEFAULT_BAG_CAPACITY
                    for item in player["bag"]:
                        assert isinstance(item["id"], int)
                        assert isinstance(item["type"], int)

                    assert isinstance(player["score"], int), "Отсутствует или некорректно поле score"
                    assert player["score"] >= 0

                assert res_json["lostObjects"], "lostObjects пуст!"
                for _, obj in res_json["lostObjects"].items():
                    assert obj["type"] in set(range(len(map_dict["lootTypes"])))
                    assert isinstance(obj["pos"], list) and len(obj["pos"]) == 2
                    assert is_point_on_roads(map_dict["roads"], obj["pos"]), f"Предмет вне дороги: {obj['pos']}"
            else:
                assert "" == res.text


if __name__ == "__main__":
    with open(CONFIG_PATH, "r", encoding="utf-8") as f:
        config = json.load(f)

    srv = LocalServer()
    print("Запуск локальных тестов scores...")
    test_map_not_found(srv)
    test_state_invalid_verb(srv)

    for m in config["maps"]:
        print(f"Проверка карты {m['id']}...")
        test_map_invalid_verb(srv, m)
        test_map_success(srv, m)
        test_state_success(srv, m)

    print("\nВСЕ ТЕСТЫ SCORES УСПЕШНО ПРОЙДЕНЫ!")
