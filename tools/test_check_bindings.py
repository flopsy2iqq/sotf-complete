"""Tests of check_bindings.py with a small made-up dump. Run it directly; ctest does."""
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_bindings as cb  # noqa: E402
import il2cpp_dump as d  # noqa: E402

DUMP = """// Image 0: mscorlib.dll - 0
// Image 1: Game.dll - 10

// Namespace: UnityEngine
public struct Vector3 // TypeDefIndex: 11
{
	// Fields
	public float x; // 0x0
	public float y; // 0x4
	public float z; // 0x8
}

// Namespace: UnityEngine
public class Transform : Component // TypeDefIndex: 12
{
	// Methods

	// RVA: 0x100 Offset: 0x100 VA: 0x180000100
	public Vector3 get_position() { }

	// RVA: 0x110 Offset: 0x110 VA: 0x180000110
	public void set_position(Vector3 value) { }

	// RVA: 0x120 Offset: 0x120 VA: 0x180000120
	private void get_position_Injected(out Vector3 ret) { }
}

// Namespace: UnityEngine
public class Component // TypeDefIndex: 13
{
	// Methods

	// RVA: 0x130 Offset: 0x130 VA: 0x180000130
	public Transform get_transform() { }
}

// Namespace: Game
public enum Mode // TypeDefIndex: 14
{
	// Fields
	public int value__; // 0x0
	public const Mode Off = 0;
	public const Mode On = 3;
}

// Namespace: Game
public abstract class Base<T> : Component // TypeDefIndex: 15
{
	// Fields
	public static T _instance; // 0x0
}

// Namespace: Game
public class Weather : Base<Weather> // TypeDefIndex: 16
{
	// Fields
	public const int Limit = 5;
	private float _wind; // 0x18
	private Mode _mode; // 0x1C
	private List<Transform> _spots; // 0x20
	private static bool _ready; // 0x0

	// Methods

	// RVA: 0x200 Offset: 0x200 VA: 0x180000200
	public static bool get_IsRaining() { }

	// RVA: 0x210 Offset: 0x210 VA: 0x180000210
	public void Set(Mode mode, float amount) { }

	// RVA: -1 Offset: -1 Slot: 4
	protected abstract void Blow(float strength);

	// RVA: 0x220 Offset: 0x220 VA: 0x180000220
	public T Find<T>() { }
}

// Namespace: System.Collections.Generic
public class List<T> // TypeDefIndex: 5
{
	// Fields
	private T[] _items; // 0x10
	private int _size; // 0x18
}
"""

HEAD = '''SC_BINDINGS("test");
SC_VALUE_TYPE(Vec3, "UnityEngine.Vector3", 12);
SC_CLASS(Weather, "Game", "Weather");
SC_CLASS(Transform, "UnityEngine", "Transform");
'''


class CheckBindings(unittest.TestCase):
    def setUp(self):
        self.dump = d.parse(DUMP.splitlines())

    def errors(self, code, icalls=None):
        return cb.check_sources([("test.cpp", HEAD + code)], self.dump, icalls).errors

    def accept(self, code, icalls=None):
        self.assertEqual(self.errors(code, icalls), [])

    def refuse(self, code, *words, icalls=None):
        errors = self.errors(code, icalls)
        self.assertEqual(len(errors), 1, errors)
        for word in words:
            self.assertIn(word, errors[0])

    def test_right_bindings_pass(self):
        self.accept('''
SC_METHOD(IsRaining, Weather, "static System.Boolean get_IsRaining()", bool());
SC_METHOD(Set, Weather, "System.Void Set(Game.Mode, System.Single)", void(Obj*, int32_t, float));
SC_VIRTUAL(Blow, Weather, "System.Void Blow(System.Single)", void(Obj*, float));
SC_FIELD(Wind, Weather, "System.Single _wind", float);
SC_FIELD(ModeField, Weather, "Game.Mode _mode", int32_t);
SC_FIELD(Ready, Weather, "static System.Boolean _ready", bool);
SC_FIELD(Spots, Weather, "System.Collections.Generic.List<UnityEngine.Transform> _spots", Obj*);
SC_CLASS_OF_FIELD(SpotList, Weather, "System.Collections.Generic.List<UnityEngine.Transform> _spots");
SC_FIELD(Size, SpotList, "System.Int32 _size", int32_t);
SC_METHOD(Position, Transform, "UnityEngine.Vector3 get_position()", Vec3(Obj*));
SC_METHOD(PositionOut, Transform, "System.Void get_position_Injected(UnityEngine.Vector3&)", void(Obj*, Vec3*));
SC_ENUM(kOn, "Game.Mode.On", 3);
''')

    def test_inherited_members_are_found_with_their_type_argument(self):
        self.accept('SC_METHOD(Tr, Transform, "UnityEngine.Transform get_transform()", Obj*(Obj*));')
        self.accept('SC_FIELD(Instance, Weather, "static Game.Weather _instance", Obj*);')
        self.refuse('SC_FIELD(Instance, Weather, "static UnityEngine.Transform _instance", Obj*);', "Game.Weather")

    def test_a_wrong_field_type_is_caught(self):
        self.refuse('SC_FIELD(Wind, Weather, "System.Int32 _wind", int32_t);', "test.cpp:5", "_wind", "System.Single")

    def test_a_wrong_return_type_is_caught(self):
        self.refuse('SC_METHOD(R, Weather, "static System.Int32 get_IsRaining()", int32_t());', "System.Boolean")

    def test_a_wrong_parameter_type_is_caught(self):
        self.refuse('SC_METHOD(S, Weather, "System.Void Set(System.Int32, System.Single)", void(Obj*, int32_t, float));',
                    "Game.Mode")

    def test_a_missing_parameter_is_caught(self):
        self.refuse('SC_METHOD(S, Weather, "System.Void Set(Game.Mode)", void(Obj*, int32_t));', "Set(")

    def test_static_against_instance_is_caught(self):
        self.refuse('SC_METHOD(R, Weather, "System.Boolean get_IsRaining()", bool(Obj*));', "static")
        self.refuse('SC_FIELD(Ready, Weather, "System.Boolean _ready", bool);', "static")
        self.refuse('SC_FIELD(Wind, Weather, "static System.Single _wind", float);', "static")

    def test_a_missing_name_is_caught(self):
        self.refuse('SC_CLASS(Gone, "Game", "Gone");', "Game.Gone")
        self.refuse('SC_CLASS(Elsewhere, "Other", "Weather");', "Other.Weather", "Game.Weather")
        self.refuse('SC_METHOD(G, Weather, "System.Void Gone()", void(Obj*));', "Gone")
        self.refuse('SC_FIELD(G, Weather, "System.Single _gone", float);', "_gone")

    def test_optional_bindings_are_checked_too(self):
        self.refuse('SC_OPTIONAL_FIELD(G, Weather, "System.Single _gone", float);', "_gone")

    def test_the_cpp_type_is_compared_with_the_real_kind(self):
        # The compiler takes an int32_t for any name it does not know and a
        # pointer for any class; only the dump tells which it is.
        self.refuse('SC_FIELD(M, Weather, "Game.Mode _mode", int64_t);', "4 bytes")
        self.refuse('SC_FIELD(M, Weather, "Game.Mode _mode", Obj*);', "enum")
        self.refuse('SC_FIELD(I, Weather, "static Game.Weather _instance", int32_t);', "class")
        self.refuse('SC_METHOD(P, Transform, "UnityEngine.Vector3 get_position()", Obj*(Obj*));', "Vector3")
        self.refuse('SC_METHOD(P, Transform, "System.Void get_position_Injected(UnityEngine.Vector3&)", '
                    'void(Obj*, Obj**));', "Vector3")

    def test_a_struct_of_the_wrong_size_is_caught(self):
        self.refuse('SC_VALUE_TYPE(Big, "UnityEngine.Vector3", 16);', "12")

    def test_constants_abstract_and_generic_members_are_refused(self):
        self.refuse('SC_FIELD(L, Weather, "static System.Int32 Limit", int32_t);', "constant")
        self.refuse('SC_METHOD(B, Weather, "System.Void Blow(System.Single)", void(Obj*, float));', "SC_VIRTUAL")
        self.refuse('SC_METHOD(F, Weather, "Game.Weather Find()", Obj*(Obj*));', "generic")
        self.refuse('SC_VIRTUAL(S, Weather, "System.Void Set(Game.Mode, System.Single)", void(Obj*, int32_t, float));',
                    "not virtual")

    def test_a_wrong_enum_value_is_caught(self):
        self.refuse('SC_ENUM(kOn, "Game.Mode.On", 1);', "3")
        self.refuse('SC_ENUM(kOn, "Game.Mode.Middle", 1);', "Middle")

    def test_an_undeclared_class_variable_is_caught(self):
        self.refuse('SC_METHOD(X, Unknown, "System.Void Set()", void(Obj*));', "Unknown")

    def test_icalls_need_the_method_and_the_engine_string(self):
        good = ('SC_ICALL(P, "System.Void UnityEngine.Transform::get_position_Injected(UnityEngine.Vector3&)", '
                'void(Obj*, Vec3*));')
        self.accept(good)
        self.accept(good, icalls={"UnityEngine.Transform::get_position_Injected"})
        self.refuse(good, "UnityPlayer.dll", icalls={"UnityEngine.Transform::other"})
        self.refuse('SC_ICALL(P, "System.Void UnityEngine.Transform::gone()", void(Obj*));', "gone")

    def test_a_stripped_icall_is_known_by_its_name_only(self):
        gone = 'SC_ENGINE_ICALL(P, "System.Void UnityEngine.Transform::gone(System.Single)", void(Obj*, float));'
        self.accept(gone, icalls={"UnityEngine.Transform::gone"})
        self.accept(gone)
        self.refuse(gone, "UnityPlayer.dll", icalls={"UnityEngine.Transform::other"})
        self.refuse('SC_ENGINE_ICALL(P, "System.Void UnityEngine.Transform::gone(System.Single)", '
                    'void(Obj*, int32_t));', "float")
        # When the dump does declare it, its types are checked after all.
        self.refuse('SC_ENGINE_ICALL(P, "System.Void UnityEngine.Transform::set_position(System.Single)", '
                    'void(Obj*, float));', "Vector3")

    def test_comments_and_macro_definitions_are_not_bindings(self):
        self.accept('''
// SC_FIELD(Gone, Weather, "System.Single _gone", float);
/* SC_FIELD(Gone, Weather, "System.Single _gone", float); */
#define SC_FIELD(var, cls, literal, ...) \\
    static Field var{literal}
''')

    def test_adjacent_literals_are_joined(self):
        self.accept('''SC_METHOD(Set, Weather, "System.Void Set(Game.Mode, "
                                              "System.Single)", void(Obj*, int32_t, float));''')

    def test_an_unreadable_binding_is_an_error(self):
        self.refuse('SC_FIELD(Wind, Weather, kName, float);', "literal")


if __name__ == "__main__":
    unittest.main(verbosity=1)
